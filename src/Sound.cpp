// Sound.cpp - ver Sound.h. Tons senoidais curtos com envelope suave,
// gerados na hora a 48 kHz estéreo e entregues ao Plat::AudioWrite
// (a mesma saída xsdk do player MP3) em pedaços pequenos.
#include "Sound.h"
#include "Platform.h"
#include <math.h>
#include <string.h>

namespace
{
volatile bool s_enabled = true;
volatile bool s_playerActive = false;
volatile bool s_stop = false;
volatile int  s_pending = -1;      // UiSound pendente, -1 = nenhum
volatile int  s_played = 0;
void* s_thread = 0;
void* s_mutex = 0;
unsigned s_lastNavMs = 0;

struct Tone { float freq; int ms; float gain; };

// Sequências discretas: navegar é um clique curto e baixo; confirmar
// sobe, voltar desce, erro é grave duplo, conclusão é arpejo curto.
const Tone* Sequence(UiSound s, int* count)
{
    static const Tone nav[]     = { { 880.0f, 35, 0.10f } };
    static const Tone confirm[] = { { 660.0f, 45, 0.14f }, { 990.0f, 60, 0.14f } };
    static const Tone back[]    = { { 660.0f, 45, 0.12f }, { 440.0f, 60, 0.12f } };
    static const Tone error[]   = { { 196.0f, 110, 0.16f }, { 147.0f, 140, 0.16f } };
    static const Tone done[]    = { { 659.0f, 70, 0.14f }, { 880.0f, 70, 0.14f },
                                    { 1318.0f, 120, 0.14f } };
    switch (s)
    {
    case SND_CONFIRM: *count = 2; return confirm;
    case SND_BACK:    *count = 2; return back;
    case SND_ERROR:   *count = 2; return error;
    case SND_DONE:    *count = 3; return done;
    default:          *count = 1; return nav;
    }
}

void PlayTone(const Tone& t)
{
    const int rate = 48000;
    int frames = rate * t.ms / 1000;
    float buf[512 * 2];
    int done = 0;
    while (done < frames && !s_stop)
    {
        int chunk = frames - done;
        if (chunk > 512) chunk = 512;
        for (int i = 0; i < chunk; ++i)
        {
            int pos = done + i;
            float env = 1.0f;
            int fade = rate * 8 / 1000;                    // 8 ms de fade
            if (pos < fade) env = (float)pos / (float)fade;
            else if (pos > frames - fade) env = (float)(frames - pos) / (float)fade;
            float v = sinf(6.2831853f * t.freq * (float)pos / (float)rate) * t.gain * env;
            buf[i * 2] = v;
            buf[i * 2 + 1] = v;
        }
        volatile bool stop = false;
        if (!Plat::AudioWrite(buf, chunk, &stop)) return;
        done += chunk;
    }
}

unsigned ThreadMain(void*)
{
    while (!s_stop)
    {
        int s = -1;
        Plat::MutexLock(s_mutex);
        s = s_pending;
        s_pending = -1;
        Plat::MutexUnlock(s_mutex);
        if (s < 0) { Plat::SleepMs(10); continue; }
        if (!s_enabled || s_playerActive) continue;
        int count = 0;
        const Tone* seq = Sequence((UiSound)s, &count);
        for (int i = 0; i < count && !s_stop; ++i) PlayTone(seq[i]);
        ++s_played;
    }
    return 0;
}

const char* ConfigPaths(int i)
{
    return i == 0 ? "Game:\\MKZip.cfg" : "Hdd:\\Apps\\MKZip\\MKZip.cfg";
}

// Nome antigo do app (até 2026-12-24): só para ler a preferência
// já salva; gravar é sempre no nome novo.
const char* OldConfigPaths(int i)
{
    return i == 0 ? "Game:\\Se7enZip.cfg" : "Hdd:\\Apps\\Se7enZip\\Se7enZip.cfg";
}

void LoadPref()
{
    for (int i = 0; i < 4; ++i)
    {
        void* f = Plat::FileOpenRead(i < 2 ? ConfigPaths(i) : OldConfigPaths(i - 2));
        if (!f) continue;
        char buf[64];
        int n = Plat::FileRead(f, buf, sizeof(buf) - 1);
        Plat::FileClose(f);
        if (n > 0)
        {
            buf[n] = 0;
            if (strstr(buf, "sons=0")) s_enabled = false;
            else if (strstr(buf, "sons=1")) s_enabled = true;
            return;
        }
    }
}

void SavePref()
{
    // Só gera na pasta onde o MKZip estiver (game: = pasta do próprio
    // .xex). Sem pasta padrão: se a pasta do app não aceitar escrita,
    // a preferência simplesmente não é salva — nada nasce em outro
    // lugar. (Ler ainda olha os caminhos antigos, só para migrar.)
    const char* text = s_enabled ? "sons=1\r\n" : "sons=0\r\n";
    void* f = Plat::FileCreate(ConfigPaths(0));
    if (!f) return;
    Plat::FileWrite(f, text, (unsigned)strlen(text));
    Plat::FileClose(f);
}
} // namespace

void Sound_Init()
{
    if (s_thread) return;
    s_stop = false;
    s_pending = -1;
    LoadPref();
    s_mutex = Plat::MutexCreate();
    s_thread = Plat::ThreadStart(ThreadMain, 0);
}

void Sound_Shutdown()
{
    if (!s_thread) return;
    s_stop = true;
    Plat::ThreadJoin(s_thread);
    s_thread = 0;
    if (s_mutex) { Plat::MutexFree(s_mutex); s_mutex = 0; }
}

void Sound_Play(UiSound s)
{
    if (!s_thread || !s_enabled || s_playerActive) return;
    if (s == SND_NAV)
    {
        unsigned now = Plat::TickMs();
        if (now - s_lastNavMs < 45) return;   // segurar o direcional não vira metralhadora
        s_lastNavMs = now;
    }
    Plat::MutexLock(s_mutex);
    s_pending = (int)s;                        // só o som mais novo importa
    Plat::MutexUnlock(s_mutex);
}

bool Sound_Enabled() { return s_enabled; }

void Sound_SetEnabled(bool on)
{
    s_enabled = on;
    SavePref();
    if (on) Sound_Play(SND_CONFIRM);
}

void Sound_SetPlayerActive(bool on) { s_playerActive = on; }
int  Sound_PlayedCount() { return s_played; }
