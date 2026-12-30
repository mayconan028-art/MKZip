// Fmt_Zip.cpp - extração ZIP: stored, Deflate (zlib), LZMA (método 14),
// ZIP64 e senha clássica ZipCrypto. Itens com AES do WinZip são relatados
// como sem suporte. Tudo em fluxo, sem limite de RAM por item.
// Listagem pelo diretório central (não precisa de senha para ver os nomes).
#include "Extract.h"
#include "zlib.h"
#include "LzmaDec.h"
#include <string.h>

extern const ISzAlloc g_SzAlloc;   // Fmt_7z.cpp

struct ZipEntry
{
    std::string name;
    u32  crc;
    u64  compSize, uncompSize, localOffset;
    u16  flags, method;
    bool isDir, isLink;
};

static inline u16 Rd16(const u8* p) { return (u16)(p[0] | (p[1] << 8)); }
static inline u32 Rd32(const u8* p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((u32)p[3] << 24); }
static inline u64 Rd64(const u8* p) { return Rd32(p) | ((u64)Rd32(p + 4) << 32); }

static bool ReadAt(InFile& f, s64 pos, void* buf, unsigned n)
{
    return InFile_Seek(f, pos) && InFile_Read(f, buf, n) == (int)n;
}

static bool ReadCentralDirectory(std::string& error, InFile& f, std::vector<ZipEntry>& out)
{
    s64 size = f.fileSize;
    if (size < 22) { error = "Não é um arquivo ZIP (pequeno demais)"; return false; }

    unsigned tail = (unsigned)(size < 65557 ? size : 65557);
    std::vector<u8> buf(tail);
    if (!ReadAt(f, size - tail, &buf[0], tail)) { error = "Não foi possível ler o ZIP"; return false; }

    int eocd = -1;
    for (int i = (int)tail - 22; i >= 0; --i)
        if (Rd32(&buf[i]) == 0x06054B50) { eocd = i; break; }
    if (eocd < 0) { error = "Registro final do ZIP não encontrado (danificado ou não é ZIP)"; return false; }

    const u8* e = &buf[eocd];
    u64 count = Rd16(e + 10), cdSize = Rd32(e + 12), cdOffset = Rd32(e + 16);
    if (Rd16(e + 4) != 0 && Rd16(e + 4) != 0xFFFF) { error = "ZIP dividido em vários discos não é suportado"; return false; }

    // ZIP64 end of central directory
    s64 eocdPos = size - tail + eocd;
    if ((count == 0xFFFF || cdSize == 0xFFFFFFFF || cdOffset == 0xFFFFFFFF) && eocdPos >= 20)
    {
        u8 loc[20], z[56];
        if (ReadAt(f, eocdPos - 20, loc, 20) && Rd32(loc) == 0x07064B50 &&
            ReadAt(f, (s64)Rd64(loc + 8), z, 56) && Rd32(z) == 0x06064B50)
        {
            count = Rd64(z + 32); cdSize = Rd64(z + 40); cdOffset = Rd64(z + 48);
        }
    }

    if (!InFile_Seek(f, (s64)cdOffset)) { error = "Não foi possível localizar o diretório do ZIP"; return false; }
    for (u64 n = 0; n < count; ++n)
    {
        u8 h[46];
        if (InFile_Read(f, h, 46) != 46 || Rd32(h) != 0x02014B50)
        {
            error = "O diretório do ZIP está danificado";
            return false;
        }
        ZipEntry ze;
        ze.flags = Rd16(h + 8); ze.method = Rd16(h + 10); ze.crc = Rd32(h + 16);
        ze.compSize = Rd32(h + 20); ze.uncompSize = Rd32(h + 24);
        unsigned nameLen = Rd16(h + 28), extraLen = Rd16(h + 30), commentLen = Rd16(h + 32);
        u32 extAttr = Rd32(h + 38);
        ze.localOffset = Rd32(h + 42);

        std::vector<u8> var(nameLen + extraLen + commentLen + 1);
        if (InFile_Read(f, &var[0], nameLen + extraLen + commentLen) != (int)(nameLen + extraLen + commentLen))
        {
            error = "O diretório do ZIP está incompleto";
            return false;
        }
        ze.name.assign((const char*)&var[0], nameLen);

        // extra fields: ZIP64 sizes, WinZip AES
        const u8* x = &var[nameLen];
        unsigned xp = 0;
        while (xp + 4 <= extraLen)
        {
            unsigned id = Rd16(x + xp), len = Rd16(x + xp + 2);
            if (xp + 4 + len > extraLen) break;   // extra truncado: ignora o resto
            const u8* d = x + xp + 4;
            if (id == 0x0001)
            {
                unsigned k = 0;
                if (ze.uncompSize == 0xFFFFFFFF && k + 8 <= len) { ze.uncompSize = Rd64(d + k); k += 8; }
                if (ze.compSize == 0xFFFFFFFF && k + 8 <= len)   { ze.compSize = Rd64(d + k); k += 8; }
                if (ze.localOffset == 0xFFFFFFFF && k + 8 <= len) { ze.localOffset = Rd64(d + k); k += 8; }
            }
            xp += 4 + len;
        }
        size_t nl = ze.name.size();
        ze.isDir = nl > 0 && (ze.name[nl - 1] == '/' || ze.name[nl - 1] == '\\');
        ze.isLink = ((extAttr >> 16) & 0170000) == 0120000;
        out.push_back(ze);
    }
    return true;
}

// ---- traditional PKWARE encryption ----
struct ZipCrypto
{
    u32 k0, k1, k2;
    const z_crc_t* tab;
    void Update(u8 c)
    {
        k0 = tab[(k0 ^ c) & 0xFF] ^ (k0 >> 8);
        k1 = (k1 + (k0 & 0xFF)) * 134775813 + 1;
        k2 = tab[(k2 ^ (k1 >> 24)) & 0xFF] ^ (k2 >> 8);
    }
    void Init(const std::string& pw)
    {
        tab = get_crc_table();
        k0 = 0x12345678; k1 = 0x23456789; k2 = 0x34567890;
        for (size_t i = 0; i < pw.size(); ++i) Update((u8)pw[i]);
    }
    void Decrypt(u8* p, unsigned n)
    {
        for (unsigned i = 0; i < n; ++i)
        {
            u32 t = (k2 | 2) & 0xFFFF;
            p[i] ^= (u8)((t * (t ^ 1)) >> 8);
            Update(p[i]);
        }
    }
};

enum { kChunk = 256 * 1024 };   // v7: pedaço maior; retry segue em 16 KiB

// Decimal sem %lld (o printf do alvo não é confiável para 64 bits aqui).
static std::string U64Str(u64 v)
{
    char tmp[24];
    int n = 0;
    if (v == 0) return "0";
    while (v) { tmp[n++] = (char)('0' + (v % 10)); v /= 10; }
    std::string s;
    while (n) s += tmp[--n];
    return s;
}

// ENTRY_DATA: os bytes lidos não fecharam (inflate/CRC/tamanho/leitura
// curta). No console isso pode ser uma leitura ruim transitória numa
// parte grande, então o chamador tenta o item de novo uma vez, reabrindo
// o conjunto dividido e lendo em pedaços de 16 KiB, antes de falhar.
enum EntryResult { ENTRY_OK, ENTRY_FAIL, ENTRY_DATA };

static EntryResult ExtractEntry(ExtractJob* j, InFile& f, const ZipEntry& ze,
                                const std::string& outPath, u8* inBuf, u8* outBuf,
                                unsigned chunk, u64* writtenOut, std::string* dataError)
{
    *writtenOut = 0;
    dataError->clear();
    bool dataErr = false;
    u8 lh[30];
    if (!ReadAt(f, (s64)ze.localOffset, lh, 30) || Rd32(lh) != 0x04034B50)
    {
        Job_Fail(j, "Cabeçalho de item danificado: %s (byte %s do compactado)",
                 ze.name.c_str(), U64Str(ze.localOffset).c_str());
        return ENTRY_FAIL;
    }
    s64 dataPos = (s64)ze.localOffset + 30 + Rd16(lh + 26) + Rd16(lh + 28);
    u64 remaining = ze.compSize;

    // encryption header
    ZipCrypto zc;
    bool encrypted = (ze.flags & 1) != 0;
    if (encrypted)
    {
        u8 check = (ze.flags & 8) ? (u8)(Rd16(lh + 10) >> 8) : (u8)(ze.crc >> 24);
        for (int attempt = 0; ; ++attempt)
        {
            if (j->password.empty() && !Job_AskPassword(j, PathName(j->archivePath).c_str()))
            {
                Job_Fail(j, "Este arquivo precisa de senha");
                return ENTRY_FAIL;
            }
            u8 hdr[12];
            if (!ReadAt(f, dataPos, hdr, 12)) { Job_Fail(j, "Dados do ZIP incompletos"); return ENTRY_FAIL; }
            zc.Init(j->password);
            zc.Decrypt(hdr, 12);
            if (hdr[11] == check) break;
            j->password.clear();
            if (attempt == 2) { Job_Fail(j, "Senha incorreta"); return ENTRY_FAIL; }
        }
        dataPos += 12;
        remaining = remaining >= 12 ? remaining - 12 : 0;
    }
    if (!InFile_Seek(f, dataPos)) { Job_Fail(j, "Não foi possível localizar os dados no ZIP"); return ENTRY_FAIL; }

    OutFile out;
    if (!j->testOnly && !Out_Open(j, out, outPath)) return ENTRY_FAIL;

    uLong crc = crc32(0L, Z_NULL, 0);
    u64 written = 0;
    bool ok = true;

    z_stream zs;
    CLzmaDec lz;
    bool lzInit = false, zInit = false;
    memset(&zs, 0, sizeof(zs));

    if (ze.method == 8)
    {
        if (inflateInit2(&zs, -MAX_WBITS) != Z_OK) { Job_Fail(j, "Falha ao iniciar o zlib"); ok = false; }
        else zInit = true;
    }
    else if (ze.method == 14)
    {
        u8 hdr[9];
        if (remaining < 9 || InFile_Read(f, hdr, 9) != 9) { Job_Fail(j, "Cabeçalho LZMA inválido"); ok = false; }
        else
        {
            if (encrypted) zc.Decrypt(hdr, 9);
            remaining -= 9;
            LzmaDec_Construct(&lz);
            if (LzmaDec_Allocate(&lz, hdr + 4, 5, &g_SzAlloc) != SZ_OK) { Job_Fail(j, "Memória insuficiente para o LZMA"); ok = false; }
            else { LzmaDec_Init(&lz); lzInit = true; }
        }
    }

    bool streamEnd = false;
    while (ok && !streamEnd && (remaining > 0 || ze.method != 0))
    {
        unsigned n = (unsigned)(remaining > chunk ? chunk : remaining);
        if (n > 0)
        {
            int got = InFile_Read(f, inBuf, n);
            if (got != (int)n)
            {
                *dataError = "Leitura curta em " + PathName(ze.name) + ": pedi " +
                             U64Str(n) + " bytes no byte " +
                             U64Str((u64)InFile_Tell(f) - (got > 0 ? (u64)got : 0)) +
                             " do compactado e vieram " + U64Str(got > 0 ? (u64)got : 0) +
                             (f.error.empty() ? std::string() : " (" + f.error + ")");
                dataErr = true; ok = false; break;
            }
            if (encrypted) zc.Decrypt(inBuf, n);
            remaining -= n;
        }
        else if (ze.method == 0)
            break;

        if (ze.method == 0)
        {
            crc = crc32(crc, inBuf, n);
            if (j->testOnly) j->bytesDone += n;
            else ok = Out_Write(j, out, inBuf, n);
            written += n;
        }
        else if (ze.method == 8)
        {
            if (n == 0)
            {
                // Acabaram os bytes comprimidos sem o fim do fluxo.
                *dataError = "Dados incompletos em " + PathName(ze.name) +
                             ": o fluxo deflate acabou depois de " + U64Str(written) +
                             " de " + U64Str(ze.uncompSize) + " bytes";
                dataErr = true; ok = false; break;
            }
            zs.next_in = inBuf; zs.avail_in = n;
            // v6: o laço é só enquanto há entrada. A condição antiga
            // (avail_in > 0 || avail_out == 0) chamava inflate de novo
            // com avail_in == 0 quando uma chamada enchia o buffer de
            // saída e consumia toda a entrada ao mesmo tempo; o zlib
            // devolve Z_BUF_ERROR (-5) sem progresso e isso era tratado
            // como "erro de dados" num arquivo íntegro (foi o que
            // derrubou o gow1_psp2_SCEA.psarc no console: dados pouco
            // compressíveis alinham entrada e saída com frequência, e
            // o ponto do alinhamento muda com o tamanho do pedaço).
            while (zs.avail_in > 0)
            {
                zs.next_out = outBuf; zs.avail_out = chunk;
                unsigned inBefore = zs.avail_in;
                int r = inflate(&zs, Z_NO_FLUSH);
                unsigned produced = chunk - zs.avail_out;
                if (r == Z_BUF_ERROR && produced == 0 && zs.avail_in == 0)
                    break;   // só falta entrada: lê o próximo pedaço
                if (r != Z_OK && r != Z_STREAM_END)
                {
                    char rb[16];
                    StrFormat(rb, sizeof(rb), "%d", r);
                    *dataError = "Erro de dados (inflate " + std::string(rb) +
                                 (zs.msg ? std::string(": ") + zs.msg : std::string()) +
                                 ") em " + PathName(ze.name) + " depois de gravar " +
                                 U64Str(written) + " de " + U64Str(ze.uncompSize) +
                                 " bytes; leitura no byte " +
                                 U64Str((u64)InFile_Tell(f) - zs.avail_in) +
                                 " do compactado";
                    dataErr = true; ok = false; break;
                }
                crc = crc32(crc, outBuf, produced);
                written += produced;
                if (produced && j->testOnly) j->bytesDone += produced;
                else if (produced && !Out_Write(j, out, outBuf, produced)) { ok = false; break; }
                if (r == Z_STREAM_END) { streamEnd = true; break; }
                if (produced == 0 && zs.avail_in == inBefore)
                {
                    // Sem progresso com entrada sobrando: não gira para sempre.
                    *dataError = "Dados incompletos em " + PathName(ze.name) +
                                 ": o fluxo deflate parou depois de " + U64Str(written) +
                                 " de " + U64Str(ze.uncompSize) + " bytes";
                    dataErr = true; ok = false; break;
                }
            }
        }
        else // LZMA
        {
            SizeT inPos = 0;
            for (;;)
            {
                SizeT outLen = chunk, inLen = n - inPos;
                u64 left = ze.uncompSize - written;
                if (outLen > left) outLen = (SizeT)left;
                ELzmaStatus st;
                SRes r = LzmaDec_DecodeToBuf(&lz, outBuf, &outLen, inBuf + inPos, &inLen,
                                             outLen == left ? LZMA_FINISH_END : LZMA_FINISH_ANY, &st);
                inPos += inLen;
                if (r != SZ_OK)
                {
                    *dataError = "Erro de dados LZMA em " + PathName(ze.name) +
                                 " depois de gravar " + U64Str(written) + " de " +
                                 U64Str(ze.uncompSize) + " bytes";
                    dataErr = true; ok = false; break;
                }
                crc = crc32(crc, outBuf, (uInt)outLen);
                written += outLen;
                if (outLen && j->testOnly) j->bytesDone += outLen;
                else if (outLen && !Out_Write(j, out, outBuf, (unsigned)outLen)) { ok = false; break; }
                if (written == ze.uncompSize || st == LZMA_STATUS_FINISHED_WITH_MARK) { streamEnd = true; break; }
                if (inLen == 0 && outLen == 0)
                {
                    if (n == 0)
                    {
                        *dataError = "Dados incompletos em " + PathName(ze.name) +
                                     ": o fluxo LZMA acabou depois de " + U64Str(written) +
                                     " de " + U64Str(ze.uncompSize) + " bytes";
                        dataErr = true; ok = false;
                    }
                    break;
                }
            }
        }
        if (j->cancel) ok = false;
    }

    if (zInit) inflateEnd(&zs);
    if (lzInit) LzmaDec_Free(&lz, &g_SzAlloc);

    if (ok && written != ze.uncompSize)
    {
        *dataError = "Tamanho não confere em " + PathName(ze.name) + ": gravei " +
                     U64Str(written) + " bytes, o ZIP diz " + U64Str(ze.uncompSize);
        dataErr = true; ok = false;
    }
    if (ok && (u32)crc != ze.crc)
    {
        if (encrypted)
        {
            Job_Fail(j, "Erro de CRC em %s (senha incorreta?)", PathName(ze.name).c_str());
            ok = false;
        }
        else
        {
            *dataError = "Erro de CRC em " + PathName(ze.name) + " (" +
                         U64Str(written) + " bytes gravados)";
            dataErr = true; ok = false;
        }
    }
    *writtenOut = written;
    bool closed = j->testOnly ? true : Out_Close(j, out, ok);
    if (dataErr) return ENTRY_DATA;
    return (closed && ok) ? ENTRY_OK : ENTRY_FAIL;
}

bool Extract_Zip(ExtractJob* j)
{
    InFile f;
    if (!InFile_Open(f, j->archivePath))
    {
        Job_Fail(j, "%s", f.error.empty() ? "Não foi possível abrir o arquivo compactado"
                                          : f.error.c_str());
        return false;
    }

    std::vector<ZipEntry> entries;
    std::string error;
    bool ok = ReadCentralDirectory(error, f, entries);
    if (!ok) Job_Fail(j, "%s", error.c_str());

    u64 total = 0;
    int files = 0;
    for (size_t i = 0; i < entries.size(); ++i)
        if (!entries[i].isDir && Job_EntryWanted(j, entries[i].name))
        { total += entries[i].uncompSize; ++files; }
    Job_SetTotals(j, total, files);
    if (ok && !j->testOnly) ok = Job_CheckSpace(j, total);

    u8* inBuf = new u8[kChunk];
    u8* outBuf = new u8[kChunk];

    for (size_t i = 0; ok && i < entries.size() && !j->cancel; ++i)
    {
        const ZipEntry& ze = entries[i];
        if (!Job_EntryWanted(j, ze.name)) continue;
        std::string outPath;
        if (ze.isLink) { j->skipped++; continue; }
        if (!j->testOnly &&
            !Job_OutputPath(j, ze.name, ze.isDir, outPath)) { if (!Job_Error(j).empty()) ok = false; continue; }
        if (ze.isDir) continue;

        Job_SetCurrent(j, ze.name);
        if (ze.method != 0 && ze.method != 8 && ze.method != 14)
        {
            j->skipped++;
            Plat::Log("Pulando %s: metodo %u sem suporte", ze.name.c_str(), ze.method);
            continue;
        }
        // v5: erro de dados num item ganha uma segunda tentativa do zero,
        // reabrindo o compactado (partes novas) e lendo em pedaços de
        // 16 KiB. No console, uma leitura ruim transitória numa parte de
        // 3,5 GiB derrubava a extração inteira no primeiro item grande.
        u64 writtenTry = 0;
        std::string dataError;
        EntryResult er = ExtractEntry(j, f, ze, outPath, inBuf, outBuf,
                                      kChunk, &writtenTry, &dataError);
        if (er == ENTRY_DATA && !j->cancel)
        {
            Plat::Log("ZIP: %s; tentando o item de novo com leituras de 16 KiB",
                      dataError.c_str());
            if (j->bytesDone >= writtenTry) j->bytesDone -= writtenTry;
            InFile_Close(f);
            if (InFile_Open(f, j->archivePath))
            {
                InFile_SetRawChunk(f, 16 * 1024);
                er = ExtractEntry(j, f, ze, outPath, inBuf, outBuf,
                                  16 * 1024, &writtenTry, &dataError);
                InFile_SetRawChunk(f, 0);
            }
            else
                er = ENTRY_FAIL;
        }
        if (er == ENTRY_DATA)
        {
            if (j->bytesDone >= writtenTry) j->bytesDone -= writtenTry;
            if (j->testOnly)
            {
                // Teste: anota o dano e continua conferindo o resto,
                // para o aviso final dizer quantos itens estão ruins.
                Plat::Log("ZIP teste: item danificado: %s", dataError.c_str());
                if (j->damaged == 0) j->damagedInfo = dataError;
                j->damaged++;
                continue;
            }
            Plat::DeleteFile(outPath);   // parcial do item que falhou
            Job_Fail(j, "%s (arquivo danificado ou parte faltando)", dataError.c_str());
            ok = false;
            break;
        }
        ok = (er == ENTRY_OK);
        if (ok) j->filesDone++;
    }

    delete[] inBuf;
    delete[] outBuf;
    InFile_Close(f);
    if (ok && j->testOnly && j->damaged > 0)
    {
        if (j->damaged == 1)
            Job_Fail(j, "%s", j->damagedInfo.c_str());
        else
        {
            char nb[32];
            StrFormat(nb, sizeof(nb), "%d", j->damaged);
            Job_Fail(j, "%s (e mais itens danificados: %s no total)",
                     j->damagedInfo.c_str(), nb);
        }
        ok = false;
    }
    if (ok && files > 0 && j->filesDone == 0 && j->damaged == 0)
    {
        Job_Fail(j, "Nenhum arquivo pôde ser extraído (compressão ou criptografia sem suporte)");
        ok = false;
    }
    return ok && !j->cancel;
}

bool List_Zip(ListJob* j)
{
    InFile f;
    if (!InFile_Open(f, j->archivePath))
    {
        j->error = f.error.empty() ? "Não foi possível abrir o arquivo compactado" : f.error;
        return false;
    }
    std::vector<ZipEntry> entries;
    bool ok = ReadCentralDirectory(j->error, f, entries);
    InFile_Close(f);
    if (!ok) return false;
    for (size_t i = 0; i < entries.size(); ++i)
    {
        ArcEntry e;
        e.name = entries[i].name;
        e.isDir = entries[i].isDir;
        e.size = entries[i].isDir ? 0 : entries[i].uncompSize;
        e.encrypted = (entries[i].flags & 1) != 0;
        j->entries.push_back(e);
    }
    return true;
}
