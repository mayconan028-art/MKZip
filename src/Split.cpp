// Split.cpp - leitura virtual concatenada de arquivo dividido bruto.
// Ver Split.h. C++03, como o resto do app (compilador antigo do Xbox 360).
#include "Split.h"
#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <map>

bool SplitPartSuffix(const std::string& fileName, int* partOut, int* widthOut)
{
    // só o nome, sem a pasta: "Hdd:\pasta.001\jogo.zip" não é parte
    size_t slash = fileName.find_last_of("\\/");
    std::string name = slash == std::string::npos ? fileName : fileName.substr(slash + 1);
    size_t dot = name.find_last_of('.');
    if (dot == std::string::npos || dot == 0) return false;
    size_t digits = name.size() - dot - 1;
    if (digits < 3 || digits > 9) return false;
    long value = 0;
    for (size_t i = dot + 1; i < name.size(); ++i)
    {
        if (!isdigit((unsigned char)name[i])) return false;
        value = value * 10 + (name[i] - '0');
    }
    if (value < 1) return false;                    // ".000" não é parte
    if (partOut) *partOut = (int)value;
    if (widthOut) *widthOut = (int)digits;
    return true;
}

std::string SplitPartPath(const std::string& anyPartPath, int part)
{
    int width = 3;
    if (!SplitPartSuffix(anyPartPath, 0, &width)) return anyPartPath;
    char num[16];
    // largura original, crescendo se o número não couber ("...999" -> "1000")
    snprintf(num, sizeof(num), "%0*d", width, part);
    return anyPartPath.substr(0, anyPartPath.size() - (size_t)width) + num;
}

std::string SplitFirstPartPath(const std::string& path)
{
    return SplitPartSuffix(path) ? SplitPartPath(path, 1) : path;
}

// Decimal sem %lld (o printf do alvo não é confiável para 64 bits aqui).
static std::string U64Str(unsigned long long v)
{
    char tmp[24];
    int n = 0;
    if (v == 0) return "0";
    while (v) { tmp[n++] = (char)('0' + (v % 10)); v /= 10; }
    std::string s;
    while (n) s += tmp[--n];
    return s;
}

static std::string BaseName(const std::string& path)
{
    size_t slash = path.find_last_of("\\/");
    return slash == std::string::npos ? path : path.substr(slash + 1);
}

// ------------------------------------------------------------------ fonte

struct SplitPartInfo
{
    std::string path;    // caminho do app ("Hdd:\pasta\jogo.zip.002")
    s64 size;
    s64 start;           // offset global do primeiro byte da parte
};

struct SplitSource
{
    std::vector<SplitPartInfo> parts;
    s64 total;
    s64 pos;             // posição global de leitura
    int cur;             // parte aberta em h (-1 = nenhuma)
    void* h;             // Plat::FileOpenRead da parte cur
    s64 partPos;         // posição dentro da parte cur
    std::string error;   // primeiro erro de leitura, pt-BR
    SplitSource() : total(0), pos(0), cur(-1), h(0), partPos(0) {}
};

static bool PartExists(const std::string& path, s64* sizeOut)
{
    bool isDir = false;
    if (!Plat::Exists(path, &isDir) || isDir) return false;
    void* h = Plat::FileOpenRead(path);
    if (!h) return false;
    s64 size = Plat::FileSize(h);
    Plat::FileClose(h);
    if (size < 0) return false;
    if (sizeOut) *sizeOut = size;
    return true;
}

SplitSource* Split_Open(const std::string& anyPartPath, std::string* error)
{
    std::string first = SplitFirstPartPath(anyPartPath);
    SplitSource* s = new SplitSource();

    // Enumera .001, .002, ... até a primeira que não existe. Se alguma
    // parte depois da lacuna existir, falta uma do meio: erro nomeando ela,
    // em vez de entregar um arquivo truncado que o formato rejeitaria com
    // uma mensagem genérica. (Se nada existe depois, é o fim do conjunto -
    // ou a cópia parou no meio, o que só o formato detecta.)
    int missing = 0;
    for (int i = 1; i <= 100000; ++i)
    {
        std::string path = SplitPartPath(first, i);
        s64 size = 0;
        if (!PartExists(path, &size)) { missing = i; break; }
        SplitPartInfo part;
        part.path = path;
        part.size = size;
        part.start = s->total;
        s->parts.push_back(part);
        s->total += size;
    }

    if (s->parts.empty())
    {
        if (error)
            *error = "Falta a primeira parte: " + BaseName(first) +
                     ". Copie todas as partes (.001, .002...) para a mesma pasta "
                     "e abra pela .001.";
        delete s;
        return 0;
    }

    for (int i = missing + 1; i <= missing + 16; ++i)
    {
        if (PartExists(SplitPartPath(first, i), 0))
        {
            if (error)
                *error = "Falta a parte " + BaseName(SplitPartPath(first, missing)) +
                         " do arquivo dividido. Copie todas as partes "
                         "(.001, .002...) para a mesma pasta.";
            delete s;
            return 0;
        }
    }
    return s;
}

s64 Split_Size(SplitSource* s) { return s ? s->total : 0; }
int Split_PartCount(SplitSource* s) { return s ? (int)s->parts.size() : 0; }
s64 Split_Tell(SplitSource* s) { return s ? s->pos : 0; }
std::string Split_Error(SplitSource* s) { return s ? s->error : std::string(); }

bool Split_Seek(SplitSource* s, s64 pos, int origin)
{
    if (!s) return false;
    s64 target = pos;
    if (origin == 1) target = s->pos + pos;
    else if (origin == 2) target = s->total + pos;
    if (target < 0) return false;
    s->pos = target;      // além do fim é permitido; a leitura devolve 0
    return true;
}

// Índice da parte que contém o offset global, ou -1 (fim/parte vazia).
static int FindPart(SplitSource* s, s64 pos)
{
    if (s->cur >= 0)
    {
        const SplitPartInfo& p = s->parts[s->cur];
        if (pos >= p.start && pos < p.start + p.size) return s->cur;
    }
    // poucas partes (3,5 GiB cada): busca linear a partir do fim, onde o
    // ZIP começa lendo (diretório central na última parte)
    for (int i = (int)s->parts.size() - 1; i >= 0; --i)
    {
        const SplitPartInfo& p = s->parts[i];
        if (p.size > 0 && pos >= p.start && pos < p.start + p.size) return i;
    }
    return -1;
}

int Split_Read(SplitSource* s, void* buf, unsigned n)
{
    if (!s) return -1;
    u8* dst = (u8*)buf;
    unsigned got = 0;
    while (got < n && s->pos < s->total)
    {
        int idx = FindPart(s, s->pos);
        if (idx < 0) break;
        const SplitPartInfo& part = s->parts[idx];
        if (s->cur != idx)
        {
            if (s->h) Plat::FileClose(s->h);
            s->h = Plat::FileOpenRead(part.path);
            s->cur = idx;
            s->partPos = -1;                    // força o seek abaixo
            if (!s->h)
            {
                if (s->error.empty())
                    s->error = "Não foi possível abrir a parte " + BaseName(part.path) +
                               " no byte " + U64Str((unsigned long long)s->pos) +
                               " do arquivo dividido (unidade removida?)";
                return got ? (int)got : -1;
            }
        }
        s64 inPart = s->pos - part.start;
        if (s->partPos != inPart)
        {
            if (!Plat::FileSeek(s->h, inPart, 0))
            {
                if (s->error.empty())
                    s->error = "Não foi possível posicionar na parte " + BaseName(part.path) +
                               ", byte " + U64Str((unsigned long long)inPart) + " da parte";
                return got ? (int)got : -1;
            }
            s->partPos = inPart;
        }
        s64 leftInPart = part.size - inPart;
        unsigned want = (unsigned)(leftInPart < (s64)(n - got) ? leftInPart : (s64)(n - got));
        int r = Plat::FileRead(s->h, dst + got, want);
        if (r <= 0 || (unsigned)r > want)
        {
            if (s->error.empty())
                s->error = "Erro de leitura na parte " + BaseName(part.path) +
                           ", byte " + U64Str((unsigned long long)inPart) +
                           " da parte (byte " + U64Str((unsigned long long)s->pos) +
                           " do arquivo dividido; unidade removida?)";
            return got ? (int)got : -1;
        }
        got += (unsigned)r;
        s->pos += r;
        s->partPos += r;
    }
    return (int)got;
}

void Split_Close(SplitSource* s)
{
    if (!s) return;
    if (s->h) Plat::FileClose(s->h);
    delete s;
}

// ------------------------------------------------------- arquivo virtual

namespace
{
struct VirtualEntry
{
    std::string anyPartPath;   // caminho do app de uma das partes
    s64 total;
};
std::map<std::string, VirtualEntry> s_virtual;
} // namespace

bool Split_RegisterVirtual(const std::string& libName, const std::string& anyPartPath,
                           std::string* error)
{
    // valida o conjunto já no registro: parte faltando vira erro claro aqui,
    // antes de a biblioteca tentar abrir e falhar com mensagem genérica
    std::string err;
    SplitSource* probe = Split_Open(anyPartPath, &err);
    if (!probe)
    {
        if (error) *error = err;
        return false;
    }
    VirtualEntry e;
    e.anyPartPath = anyPartPath;
    e.total = Split_Size(probe);
    Split_Close(probe);
    s_virtual[libName] = e;
    return true;
}

void Split_UnregisterVirtual(const std::string& libName)
{
    s_virtual.erase(libName);
}

s64 Split_VirtualSize(const std::string& libName)
{
    std::map<std::string, VirtualEntry>::const_iterator it = s_virtual.find(libName);
    return it == s_virtual.end() ? -1 : it->second.total;
}

SplitSource* Split_OpenVirtual(const std::string& libName)
{
    std::map<std::string, VirtualEntry>::const_iterator it = s_virtual.find(libName);
    if (it == s_virtual.end()) return 0;
    return Split_Open(it->second.anyPartPath, 0);
}
