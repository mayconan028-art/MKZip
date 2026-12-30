// Player.cpp - player MP3 embutido (v3).
//
// Uma thread lê o arquivo em blocos grandes, decodifica com o minimp3
// (lieff/minimp3, CC0; ver third_party/minimp3), reamostra linearmente para
// 48 kHz estéreo float e entrega ao Plat::AudioWrite, que bloqueia no ritmo
// do hardware. Pausar = parar de alimentar (o driver toca silêncio); parar
// passa o flag "stop" ao AudioWrite para cancelar mesmo bloqueado.
//
// Limites conhecidos:
// - A busca (+/-10 s) é aproximada: pula para o deslocamento proporcional
//   no arquivo e o minimp3 ressincroniza no próximo frame válido. Em VBR
//   sem cabeçalho Xing/Info o erro pode ser de alguns segundos.
// - A duração vem do Xing/Info quando existe; senão é estimada pelo
//   bitrate do primeiro frame (exata em CBR, aproximada em VBR).
// - O áudio já entregue ao driver continua tocando por um instante depois
//   de pausar/buscar (o tamanho desse rabo é do driver, não daqui).
#include "Player.h"
#include <string.h>
#include <math.h>

#define MINIMP3_ONLY_MP3
#define MINIMP3_NO_SIMD          // PowerPC do Xbox 360 não tem SSE/NEON
#define MINIMP3_IMPLEMENTATION
#include "minimp3.h"

namespace
{

const int IN_SIZE      = 128 * 1024;  // buffer de entrada (vários frames)
const int REFILL_BELOW = 32 * 1024;   // recarrega antes de decodificar
const int KEEP_TAIL    = 8 * 1024;    // rabo preservado ao pular lixo
const int OUT_CAP      = 16 * 1024;   // frames de saída por frame MP3
const int OUT_HZ       = 48000;

u32 Be32(const u8* p)
{
    return ((u32)p[0] << 24) | ((u32)p[1] << 16) | ((u32)p[2] << 8) | (u32)p[3];
}

int Synchsafe(const u8* p)   // 7 bits por byte (ID3v2.4)
{
    return ((p[0] & 0x7F) << 21) | ((p[1] & 0x7F) << 14) |
           ((p[2] & 0x7F) << 7)  |  (p[3] & 0x7F);
}

void Fail(Mp3Player* p, const char* msg)
{
    p->error = msg;
    p->failed = true;
    Plat::Log("Player: erro: %s", msg);
}

// ------------------------------------------------------------- ID3v2 texto

void AppendUtf8(std::string& out, unsigned cp)
{
    if (cp < 0x80)
    {
        out += (char)cp;
    }
    else if (cp < 0x800)
    {
        out += (char)(0xC0 | (cp >> 6));
        out += (char)(0x80 | (cp & 0x3F));
    }
    else if (cp < 0x10000)
    {
        out += (char)(0xE0 | (cp >> 12));
        out += (char)(0x80 | ((cp >> 6) & 0x3F));
        out += (char)(0x80 | (cp & 0x3F));
    }
    else
    {
        out += (char)(0xF0 | (cp >> 18));
        out += (char)(0x80 | ((cp >> 12) & 0x3F));
        out += (char)(0x80 | ((cp >> 6) & 0x3F));
        out += (char)(0x80 | (cp & 0x3F));
    }
}

// Primeiro valor de um frame de texto ID3 (o byte inicial diz a codificação:
// 0 Latin-1, 1 UTF-16 com BOM, 2 UTF-16BE, 3 UTF-8), convertido p/ UTF-8.
std::string DecodeId3Text(const u8* data, int len)
{
    if (len <= 0) return std::string();
    int enc = data[0];
    data++;
    len--;

    std::string out;
    if (enc == 0)                       // Latin-1
    {
        for (int i = 0; i < len && data[i]; i++)
            AppendUtf8(out, data[i]);
    }
    else if (enc == 3)                  // UTF-8
    {
        for (int i = 0; i < len && data[i]; i++)
            out += (char)data[i];
    }
    else if (enc == 1 || enc == 2)      // UTF-16
    {
        bool be = (enc == 2);
        int i = 0;
        if (len >= 2 && data[0] == 0xFF && data[1] == 0xFE)      { be = false; i = 2; }
        else if (len >= 2 && data[0] == 0xFE && data[1] == 0xFF) { be = true;  i = 2; }
        else if (enc == 1)
        {
            // sem BOM: adivinha pela posição dos bytes zero (texto ASCII
            // em UTF-16BE tem zero no byte par, em LE no ímpar)
            int evenZero = 0, oddZero = 0;
            for (int k = 0; k + 1 < len; k += 2)
            {
                if (data[k] == 0)     evenZero++;
                if (data[k + 1] == 0) oddZero++;
            }
            be = evenZero > oddZero;
        }
        for (; i + 1 < len; i += 2)
        {
            unsigned u = be ? ((unsigned)data[i] << 8) | data[i + 1]
                            : (unsigned)data[i] | ((unsigned)data[i + 1] << 8);
            if (u == 0) break;                       // fim / próximo valor
            if (u >= 0xD800 && u <= 0xDBFF && i + 3 < len)
            {
                unsigned u2 = be ? ((unsigned)data[i + 2] << 8) | data[i + 3]
                                 : (unsigned)data[i + 2] | ((unsigned)data[i + 3] << 8);
                if (u2 >= 0xDC00 && u2 <= 0xDFFF)    // par substituto
                {
                    AppendUtf8(out, 0x10000 + ((u - 0xD800) << 10) + (u2 - 0xDC00));
                    i += 2;
                    continue;
                }
            }
            AppendUtf8(out, (u >= 0xD800 && u <= 0xDFFF) ? 0xFFFD : u);
        }
    }

    while (!out.empty() && (out[0] == ' ' || out[0] == '\t'))
        out.erase(0, 1);
    while (!out.empty() && (out[out.size() - 1] == ' ' || out[out.size() - 1] == '\t'))
        out.erase(out.size() - 1);
    return out;
}

bool ReadExact(void* f, u8* buf, int n)
{
    int got = 0;
    while (got < n)
    {
        int r = Plat::FileRead(f, buf + got, (unsigned)(n - got));
        if (r <= 0) return false;
        got += r;
    }
    return true;
}

// ------------------------------------------------------------ Xing / Info

// Duração pelo cabeçalho Xing/Info do primeiro frame (contagem de frames).
bool ParseXingDuration(const u8* frame, int frameLen, int hz, int* durationSec)
{
    if (frameLen < 4 || hz <= 0) return false;
    int version = (frame[1] >> 3) & 3;          // 3 = MPEG1, 2/0 = MPEG2/2.5
    if (version == 1) return false;
    bool mono = ((frame[3] >> 6) & 3) == 3;
    bool crc  = (frame[1] & 1) == 0;
    int sideInfo = (version == 3) ? (mono ? 17 : 32) : (mono ? 9 : 17);
    int off = 4 + (crc ? 2 : 0) + sideInfo;
    if (frameLen < off + 12) return false;
    if (memcmp(frame + off, "Xing", 4) != 0 && memcmp(frame + off, "Info", 4) != 0)
        return false;
    u32 flags = Be32(frame + off + 4);
    if ((flags & 1) == 0) return false;         // sem contagem de frames
    u32 frames = Be32(frame + off + 8);
    if (frames == 0) return false;
    int samplesPerFrame = (version == 3) ? 1152 : 576;
    *durationSec = (int)((double)frames * samplesPerFrame / hz + 0.5);
    return true;
}

// ----------------------------------------------------------------- thread

struct PlayerCtx
{
    Mp3Player* p;
    void*      file;
    s64        fileSize;
    u8*        inBuf;
    int        inPos, inLen;     // bytes válidos: inBuf[inPos..inLen)
    s64        bufOffset;        // deslocamento de inBuf[0] no arquivo
    bool       eof;
    mp3dec_t   dec;
    short      pcm[MINIMP3_MAX_SAMPLES_PER_FRAME];
    float*     outBuf;
    // reamostrador linear com continuidade entre frames
    double     phase;            // posição (em amostras de entrada) da
                                 // próxima saída, relativa ao frame atual
    float      prevL, prevR;     // última amostra do frame anterior
    // posição
    double     baseSec;          // segundo correspondente a delivered = 0
    u64        delivered;        // frames de 48 kHz entregues desde a base
    bool       audioOpen;
    bool       everDecoded;
    bool       durationFromXing;
    int        framesDecoded;

    PlayerCtx()
        : p(0), file(0), fileSize(0), inBuf(0), inPos(0), inLen(0),
          bufOffset(0), eof(false), outBuf(0), phase(0), prevL(0), prevR(0),
          baseSec(0), delivered(0), audioOpen(false), everDecoded(false),
          durationFromXing(false), framesDecoded(0) {}
};

// 1 = leu algo (ou buffer cheio), 0 = fim do arquivo, -1 = erro de leitura
int Refill(PlayerCtx* c)
{
    if (c->inPos > 0)
    {
        memmove(c->inBuf, c->inBuf + c->inPos, (size_t)(c->inLen - c->inPos));
        c->bufOffset += c->inPos;
        c->inLen -= c->inPos;
        c->inPos = 0;
    }
    if (c->inLen >= IN_SIZE) return 1;
    int n = Plat::FileRead(c->file, c->inBuf + c->inLen,
                           (unsigned)(IN_SIZE - c->inLen));
    if (n < 0) return -1;
    if (n == 0) { c->eof = true; return 0; }
    c->inLen += n;
    return 1;
}

int TakeSeekDelta(Mp3Player* p)
{
    if (p->mutex) Plat::MutexLock(p->mutex);
    int d = p->seekDelta;
    p->seekDelta = 0;
    if (p->mutex) Plat::MutexUnlock(p->mutex);
    return d;
}

void ApplySeek(PlayerCtx* c, int delta)
{
    Mp3Player* p = c->p;
    int target = p->positionSec + delta;
    if (target < 0) target = 0;
    if (p->durationSec > 0 && target > p->durationSec)
        target = p->durationSec;

    s64 offset;
    if (p->durationSec > 0 && c->fileSize > 0)
        offset = (s64)((double)c->fileSize * target / p->durationSec);
    else if (p->bitrateKbps > 0)
        offset = (s64)target * p->bitrateKbps * 1000 / 8;
    else
    {
        Plat::Log("Player: busca ignorada, duracao desconhecida");
        return;
    }
    if (offset < 0) offset = 0;
    if (offset > c->fileSize) offset = c->fileSize;

    if (!Plat::FileSeek(c->file, offset, 0))
    {
        Plat::Log("Player: busca falhou");
        return;
    }
    c->inPos = c->inLen = 0;
    c->bufOffset = offset;
    c->eof = false;
    mp3dec_init(&c->dec);
    c->phase = 0;
    c->prevL = c->prevR = 0;
    c->baseSec = target;
    c->delivered = 0;
    p->positionSec = target;
    Plat::Log("Player: busca para %d s (deslocamento %d KB)",
              target, (int)(offset / 1024));
}

// Reamostra um frame decodificado para 48 kHz estéreo em c->outBuf.
// Devolve quantos frames de saída gerou.
int Resample(PlayerCtx* c, int samples, int channels, int hz)
{
    double step = (double)hz / OUT_HZ;
    double t = c->phase;
    int out = 0;
    while (t < samples - 1 && out < OUT_CAP)
    {
        int i = (int)floor(t);           // pode ser -1 (frame anterior)
        float frac = (float)(t - i);
        float l0, r0, l1, r1;
        if (i < 0) { l0 = c->prevL; r0 = c->prevR; }
        else if (channels == 1) { l0 = r0 = c->pcm[i] / 32768.0f; }
        else { l0 = c->pcm[i * 2] / 32768.0f; r0 = c->pcm[i * 2 + 1] / 32768.0f; }
        if (channels == 1) { l1 = r1 = c->pcm[i + 1] / 32768.0f; }
        else { l1 = c->pcm[(i + 1) * 2] / 32768.0f; r1 = c->pcm[(i + 1) * 2 + 1] / 32768.0f; }
        c->outBuf[out * 2]     = l0 + (l1 - l0) * frac;
        c->outBuf[out * 2 + 1] = r0 + (r1 - r0) * frac;
        out++;
        t += step;
    }
    c->phase = t - samples;
    if (samples > 0)
    {
        if (channels == 1)
            c->prevL = c->prevR = c->pcm[samples - 1] / 32768.0f;
        else
        {
            c->prevL = c->pcm[(samples - 1) * 2] / 32768.0f;
            c->prevR = c->pcm[(samples - 1) * 2 + 1] / 32768.0f;
        }
    }
    return out;
}

// Espera enquanto pausado, segurando o bloco já decodificado.
// 0 = pode tocar, 1 = parar, 2 = busca pendente (descartar o bloco)
int WaitWhilePaused(PlayerCtx* c)
{
    Mp3Player* p = c->p;
    while (p->paused && !p->stop && p->seekDelta == 0)
        Plat::SleepMs(10);
    if (p->stop) return 1;
    if (p->seekDelta != 0) return 2;
    return 0;
}

unsigned PlayerThread(void* arg)
{
    Mp3Player* p = (Mp3Player*)arg;
    PlayerCtx* c = new PlayerCtx();
    c->p = p;
    c->inBuf = new u8[IN_SIZE];
    c->outBuf = new float[OUT_CAP * 2];

    c->file = Plat::FileOpenRead(p->path);
    if (!c->file)
    {
        Fail(p, "Não foi possível abrir o arquivo.");
    }
    else
    {
        c->fileSize = Plat::FileSize(c->file);
        if (c->fileSize < 0) c->fileSize = 0;
        mp3dec_init(&c->dec);
        Plat::Log("Player: tocando %s (%d KB)",
                  p->path.c_str(), (int)(c->fileSize / 1024));

        bool readError = false;
        while (!p->stop)
        {
            // busca só depois do 1º frame (precisa de duração/bitrate);
            // até lá o pedido fica pendente
            if (c->everDecoded)
            {
                int d = TakeSeekDelta(p);
                if (d != 0) ApplySeek(c, d);
            }
            if (p->paused) { Plat::SleepMs(20); continue; }

            int avail = c->inLen - c->inPos;
            if (avail < REFILL_BELOW && !c->eof)
            {
                if (Refill(c) < 0) { readError = true; break; }
                continue;
            }
            if (avail <= 0) break;       // fim do arquivo

            mp3dec_frame_info_t info;
            memset(&info, 0, sizeof(info));
            int samples = mp3dec_decode_frame(&c->dec, c->inBuf + c->inPos,
                                              avail, c->pcm, &info);
            if (info.frame_bytes <= 0)
            {
                // frame incompleto no fim do buffer: traz mais dados
                if (c->eof) break;
                if (avail >= IN_SIZE) { c->inPos++; continue; }
                if (Refill(c) < 0) { readError = true; break; }
                continue;
            }

            if (samples > 0 && info.hz > 0 &&
                (info.channels == 1 || info.channels == 2))
            {
                if (!c->everDecoded)
                {
                    p->hz = info.hz;
                    p->bitrateKbps = info.bitrate_kbps;
                    p->channels = info.channels;
                    Plat::Log("Player: %d Hz, %d kbps, %d canal(is)",
                              info.hz, info.bitrate_kbps, info.channels);
                }
                if (!c->durationFromXing && c->framesDecoded < 4)
                {
                    const u8* frame = c->inBuf + c->inPos + info.frame_offset;
                    int frameLen = info.frame_bytes - info.frame_offset;
                    int dur = 0;
                    if (ParseXingDuration(frame, frameLen, info.hz, &dur))
                    {
                        p->durationSec = dur;
                        c->durationFromXing = true;
                        Plat::Log("Player: duracao %d s (Xing/Info)", dur);
                    }
                    else if (p->durationSec == 0 && info.bitrate_kbps > 0)
                    {
                        s64 audioBytes = c->fileSize -
                            (c->bufOffset + c->inPos + info.frame_offset);
                        if (audioBytes > 0)
                        {
                            p->durationSec = (int)(audioBytes * 8 /
                                                   (info.bitrate_kbps * 1000));
                            Plat::Log("Player: duracao estimada %d s",
                                      p->durationSec);
                        }
                    }
                }
                c->everDecoded = true;
                c->framesDecoded++;

                int outFrames = Resample(c, samples, info.channels, info.hz);
                c->inPos += info.frame_bytes;
                if (outFrames <= 0) continue;

                int w = WaitWhilePaused(c);
                if (w == 1) break;
                if (w == 2) continue;    // busca: descarta e reposiciona

                if (!c->audioOpen)
                {
                    if (!Plat::AudioOpen())
                    {
                        Fail(p, "Não foi possível abrir a saída de áudio.");
                        break;
                    }
                    c->audioOpen = true;
                }
                if (!Plat::AudioWrite(c->outBuf, outFrames, &p->stop))
                {
                    if (!p->stop)
                        Fail(p, "Falha na saída de áudio.");
                    break;
                }
                c->delivered += (u64)outFrames;
                p->positionSec = (int)(c->baseSec + c->delivered / (double)OUT_HZ);
            }
            else
            {
                // lixo entre frames, tag ou frame pulado pelo decodificador.
                // Sem EOF, preserva um rabo: o minimp3 pode ter descartado
                // um frame válido que só se confirma com os bytes seguintes.
                int consume = info.frame_bytes;
                if (!c->eof && avail > KEEP_TAIL && consume > avail - KEEP_TAIL)
                    consume = avail - KEEP_TAIL;
                if (consume <= 0) consume = 1;
                c->inPos += consume;
            }
        }

        if (!p->stop && !p->failed)
        {
            if (readError && !c->everDecoded)
                Fail(p, "Não foi possível ler o arquivo.");
            else if (!c->everDecoded)
                Fail(p, "Arquivo MP3 inválido ou sem áudio.");
            else
            {
                if (readError)
                    Plat::Log("Player: leitura interrompida no meio do arquivo");
                p->finished = true;
                Plat::Log("Player: fim do arquivo (%d s)", p->positionSec);
            }
        }
    }

    if (c->audioOpen) Plat::AudioClose();
    if (c->file) Plat::FileClose(c->file);
    delete[] c->inBuf;
    delete[] c->outBuf;
    delete c;
    return 0;
}

} // namespace

// ------------------------------------------------------------------ público

Mp3Player* Player_Start(const std::string& path)
{
    Mp3Player* p = new Mp3Player();
    p->path = path;
    Mp3_ParseId3(path, p->title, p->artist);
    p->mutex = Plat::MutexCreate();
    p->thread = Plat::ThreadStart(PlayerThread, p);
    if (!p->thread)
    {
        p->error = "Não foi possível iniciar o player.";
        p->failed = true;
        Plat::Log("Player: nao foi possivel iniciar a thread");
    }
    return p;
}

void Player_TogglePause(Mp3Player* p)
{
    if (!p || p->finished || p->failed) return;
    p->paused = !p->paused;
}

void Player_SeekSeconds(Mp3Player* p, int deltaSec)
{
    if (!p || deltaSec == 0) return;
    if (p->mutex) Plat::MutexLock(p->mutex);
    p->seekDelta += deltaSec;
    if (p->mutex) Plat::MutexUnlock(p->mutex);
}

void Player_Stop(Mp3Player* p)
{
    if (!p) return;
    p->stop = true;
    p->paused = false;
    if (p->thread)
    {
        Plat::ThreadJoin(p->thread);
        p->thread = 0;
    }
}

void Player_Free(Mp3Player* p)
{
    if (!p) return;
    Player_Stop(p);
    if (p->mutex) Plat::MutexFree(p->mutex);
    delete p;
}

bool Mp3_ParseId3(const std::string& path, std::string& title, std::string& artist)
{
    title.clear();
    artist.clear();

    void* f = Plat::FileOpenRead(path);
    if (!f) return false;
    u8 hdr[10];
    if (!ReadExact(f, hdr, 10) || memcmp(hdr, "ID3", 3) != 0)
    {
        Plat::FileClose(f);
        return false;
    }
    int ver = hdr[3];                    // 2, 3 ou 4
    int flags = hdr[5];
    if (ver < 2 || ver > 4)
    {
        Plat::FileClose(f);
        return false;
    }
    s64 tagSize = Synchsafe(hdr + 6);
    const s64 CAP = 8 * 1024 * 1024;     // teto de leitura da tag
    int toRead = (int)(tagSize < CAP ? tagSize : CAP);
    u8* buf = new u8[toRead > 0 ? toRead : 1];
    int got = 0;
    while (got < toRead)
    {
        int r = Plat::FileRead(f, buf + got, (unsigned)(toRead - got));
        if (r <= 0) break;
        got += r;
    }
    Plat::FileClose(f);

    int pos = 0;
    if (flags & 0x40)                    // cabeçalho estendido
    {
        if (ver == 3 && got >= 4)      pos = 4 + (int)Be32(buf);
        else if (ver == 4 && got >= 4) pos = Synchsafe(buf);
    }
    bool tagUnsync = (flags & 0x80) != 0;

    while (title.empty() || artist.empty())
    {
        int headerLen, frameSize;
        bool frameUnsync = false;
        if (ver == 2)                    // IDs de 3 letras, tamanho de 3 bytes
        {
            if (pos + 6 > got || buf[pos] == 0) break;
            headerLen = 6;
            frameSize = (buf[pos + 3] << 16) | (buf[pos + 4] << 8) | buf[pos + 5];
        }
        else
        {
            if (pos + 10 > got || buf[pos] == 0) break;
            headerLen = 10;
            frameSize = (ver == 4) ? Synchsafe(buf + pos + 4)
                                   : (int)Be32(buf + pos + 4);
            if (ver == 4 && (buf[pos + 9] & 0x02)) frameUnsync = true;
        }
        if (frameSize < 0 || pos + headerLen + frameSize > got) break;

        bool isTitle  = (ver == 2) ? memcmp(buf + pos, "TT2", 3) == 0
                                   : memcmp(buf + pos, "TIT2", 4) == 0;
        bool isArtist = (ver == 2) ? memcmp(buf + pos, "TP1", 3) == 0
                                   : memcmp(buf + pos, "TPE1", 4) == 0;
        if ((isTitle && title.empty()) || (isArtist && artist.empty()))
        {
            const u8* data = buf + pos + headerLen;
            std::string text;
            if (tagUnsync || frameUnsync)
            {
                // desfaz o "unsynchronisation": tira o 0x00 depois de 0xFF
                u8* tmp = new u8[frameSize > 0 ? frameSize : 1];
                int w = 0;
                for (int i = 0; i < frameSize; i++)
                {
                    tmp[w++] = data[i];
                    if (data[i] == 0xFF && i + 1 < frameSize && data[i + 1] == 0)
                        i++;
                }
                text = DecodeId3Text(tmp, w);
                delete[] tmp;
            }
            else
            {
                text = DecodeId3Text(data, frameSize);
            }
            if (isTitle) title = text;
            else         artist = text;
        }
        pos += headerLen + frameSize;
    }

    delete[] buf;
    return !title.empty() || !artist.empty();
}
