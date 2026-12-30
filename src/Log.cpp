// Log.cpp - ver Log.h: MKZip.log só na pasta do próprio app.
#include "Log.h"
#include <stdio.h>
#include <string.h>

namespace
{
std::string s_path;
const u64 kMaxLogBytes = 512 * 1024;   // leve: passou disso, recomeça

bool StartsWithNoCase(const std::string& s, const char* prefix)
{
    size_t n = strlen(prefix);
    if (s.size() < n) return false;
    for (size_t i = 0; i < n; ++i)
    {
        char a = s[i], b = prefix[i];
        if (a >= 'A' && a <= 'Z') a = (char)(a - 'A' + 'a');
        if (b >= 'A' && b <= 'Z') b = (char)(b - 'A' + 'a');
        if (a != b) return false;
    }
    return true;
}

void AppendLine(const std::string& line)
{
    if (s_path.empty()) return;
    void* f = Plat::FileOpenAppend(s_path);
    if (!f) return;                    // pasta do app sem escrita: sem log, sem cair em outro lugar
    std::string out = line;
    if (out.empty() || out[out.size() - 1] != '\n') out += "\r\n";
    Plat::FileWrite(f, out.data(), (unsigned)out.size());
    Plat::FileClose(f);
}
} // namespace

std::string Log_PathForModule(const std::string& modulePath)
{
    std::string p = modulePath;
    for (size_t i = 0; i < p.size(); ++i)
        if (p[i] == '/') p[i] = '\\';
    // Caminho de dispositivo do kernel -> unidade do app.
    static const struct { const char* device; const char* drive; } kMap[] = {
        { "\\Device\\Harddisk0\\Partition1", "Hdd:" },
        { "\\Device\\Mass0", "Usb0:" },
        { "\\Device\\Mass1", "Usb1:" },
        { "\\Device\\Mass2", "Usb2:" },
        { "\\Device\\Cdrom0", "Dvd:" },
    };
    for (size_t i = 0; i < sizeof(kMap) / sizeof(kMap[0]); ++i)
    {
        size_t n = strlen(kMap[i].device);
        if (StartsWithNoCase(p, kMap[i].device) &&
            (p.size() == n || p[n] == '\\'))
        {
            p = std::string(kMap[i].drive) + p.substr(n);
            break;
        }
    }
    size_t slash = p.find_last_of('\\');
    if (slash == std::string::npos)
        return "Game:\\MKZip.log";   // sem módulo: pasta do título lançado
    return p.substr(0, slash + 1) + "MKZip.log";
}

void Log_Init()
{
    s_path = Log_PathForModule(Plat::ModulePath());
    // Log antigo gigante não cresce para sempre: recomeça do zero.
    void* f = Plat::FileOpenRead(s_path);
    if (f)
    {
        s64 size = Plat::FileSize(f);
        Plat::FileClose(f);
        if (size > (s64)kMaxLogBytes)
        {
            void* t = Plat::FileCreate(s_path);
            if (t) Plat::FileClose(t);
        }
    }
    char clock[16];
    Plat::ClockText(clock, sizeof(clock));
    AppendLine(std::string("[") + clock + "] MKZip iniciado - log na pasta do app: " + s_path);
}

void Log_Line(const std::string& line)
{
    std::string clean = line;
    for (size_t i = 0; i < clean.size(); ++i)
        if (clean[i] == '\n' || clean[i] == '\r') clean[i] = ' ';
    char clock[16];
    Plat::ClockText(clock, sizeof(clock));
    AppendLine(std::string("[") + clock + "] " + clean);
}

void Log_Operation(const char* tipo, const std::string& nome,
                   int itens, u64 bytes, unsigned duracaoMs,
                   const char* resultado)
{
    char speed[32];
    if (duracaoMs > 0 && bytes > 0)
        snprintf(speed, sizeof(speed), "%.2f MB/s",
                 (double)bytes / 1048576.0 / ((double)duracaoMs / 1000.0));
    else
        snprintf(speed, sizeof(speed), "- MB/s");
    char tail[192];
    snprintf(tail, sizeof(tail),
             " | itens: %d | tamanho: %llu bytes | tempo: %u.%03us | velocidade: %s | resultado: %s",
             itens, (unsigned long long)bytes,
             duracaoMs / 1000, duracaoMs % 1000, speed,
             resultado ? resultado : "?");
    Log_Line(std::string(tipo ? tipo : "operacao") + ": " + nome + tail);
}

std::string Log_Path() { return s_path; }
