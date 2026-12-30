// Extract.cpp - thread do trabalho, progresso, caminhos seguros, E/S com buffer
#include "Extract.h"
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <ctype.h>

// ------------------------------------------------------------------ utils

int StrFormat(char* buf, int size, const char* fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
#ifdef _MSC_VER
    int n = _vsnprintf_s(buf, size, _TRUNCATE, fmt, ap);
#else
    int n = vsnprintf(buf, size, fmt, ap);
#endif
    va_end(ap);
    return n;
}

std::string FormatBytes(u64 n)
{
    char b[32];
    if (n < 1024)                 StrFormat(b, sizeof(b), "%u B", (unsigned)n);
    else if (n < 1024 * 1024)     StrFormat(b, sizeof(b), "%.1f KB", n / 1024.0);
    else if (n < (u64)1 << 30)    StrFormat(b, sizeof(b), "%.1f MB", n / 1048576.0);
    else                          StrFormat(b, sizeof(b), "%.2f GB", n / 1073741824.0);
    for (int i = 0; b[i]; ++i) if (b[i] == '.') b[i] = ',';   // pt-BR: 1,5 MB
    return b;
}

bool EndsWithNoCase(const std::string& s, const char* suffix)
{
    size_t n = strlen(suffix);
    if (s.size() < n) return false;
    for (size_t i = 0; i < n; ++i)
        if (tolower((unsigned char)s[s.size() - n + i]) != tolower((unsigned char)suffix[i]))
            return false;
    return true;
}

std::string PathJoin(const std::string& dir, const std::string& name)
{
    if (dir.empty()) return name;
    if (dir[dir.size() - 1] == '\\') return dir + name;
    return dir + "\\" + name;
}

std::string PathParent(const std::string& path)
{
    std::string p = path;
    while (p.size() > 1 && p[p.size() - 1] == '\\' && p[p.size() - 2] != ':') p.erase(p.size() - 1);
    size_t pos = p.find_last_of('\\');
    if (pos == std::string::npos) return p;
    if (pos > 0 && p[pos - 1] == ':') return p.substr(0, pos + 1);   // "Hdd:\"
    return p.substr(0, pos);
}

std::string PathName(const std::string& path)
{
    size_t pos = path.find_last_of("\\/");
    return pos == std::string::npos ? path : path.substr(pos + 1);
}

std::string StripArchiveExt(const std::string& name)
{
    static const char* exts[] = { ".tar.gz", ".tgz", ".zip", ".7z", ".rar", ".tar", ".gz", 0 };
    std::string n = name;
    // dividido bruto: "jogo.zip.001" -> tira o ".001" e depois o ".zip"
    int part = 0, width = 0;
    if (SplitPartSuffix(n, &part, &width) &&
        DetectArchiveType(n.substr(0, n.size() - (size_t)width - 1)) != ARC_NONE)
        n.erase(n.size() - (size_t)width - 1);
    for (int i = 0; exts[i]; ++i)
        if (EndsWithNoCase(n, exts[i])) { n.erase(n.size() - strlen(exts[i])); break; }
    // "movie.part1" -> "movie"
    size_t p = n.size();
    while (p > 0 && isdigit((unsigned char)n[p - 1])) --p;
    if (p >= 5 && p < n.size() && EndsWithNoCase(n.substr(0, p), ".part"))
        n.erase(p - 5);
    return n.empty() ? std::string("compactado") : n;
}

// ------------------------------------------------------------- arc types

static ArcType DetectPlainArchiveType(const std::string& n)
{
    if (EndsWithNoCase(n, ".zip"))                                return ARC_ZIP;
    if (EndsWithNoCase(n, ".7z"))                                 return ARC_7Z;
    if (EndsWithNoCase(n, ".rar"))                                return ARC_RAR;
    if (EndsWithNoCase(n, ".tar.gz") || EndsWithNoCase(n, ".tgz")) return ARC_TGZ;
    if (EndsWithNoCase(n, ".tar"))                                return ARC_TAR;
    if (EndsWithNoCase(n, ".gz"))                                 return ARC_GZ;
    return ARC_NONE;
}

ArcType DetectArchiveType(const std::string& n)
{
    ArcType t = DetectPlainArchiveType(n);
    if (t != ARC_NONE) return t;
    // dividido bruto (v4): "jogo.zip.001" é o ZIP cortado em partes;
    // o formato é o da extensão antes do número da parte
    int part = 0, width = 0;
    if (SplitPartSuffix(n, &part, &width))
        return DetectPlainArchiveType(n.substr(0, n.size() - (size_t)width - 1));
    return ARC_NONE;
}

int SplitPartNumber(const std::string& fileName)
{
    int part = 0, width = 0;
    if (!SplitPartSuffix(fileName, &part, &width)) return 0;
    // só é parte de dividido se antes do número houver um compactado
    // ("filme.mkv.001" continua sendo um arquivo comum)
    if (DetectPlainArchiveType(fileName.substr(0, fileName.size() - (size_t)width - 1)) == ARC_NONE)
        return 0;
    return part;
}

const char* ArcTypeLabel(ArcType t)
{
    switch (t)
    {
    case ARC_ZIP: return "ZIP";  case ARC_7Z:  return "7Z";  case ARC_RAR: return "RAR";
    case ARC_TAR: return "TAR";  case ARC_TGZ: return "TGZ"; case ARC_GZ:  return "GZ";
    default:      return "";
    }
}

const char* ArcTypeDescription(ArcType t)
{
    switch (t)
    {
    case ARC_ZIP: return "Arquivo ZIP";   case ARC_7Z:  return "Arquivo 7-Zip";
    case ARC_RAR: return "Arquivo RAR";   case ARC_TAR: return "Arquivo TAR";
    case ARC_TGZ: return "Arquivo TAR.GZ";  case ARC_GZ: return "Arquivo GZip";
    default:      return "Arquivo";
    }
}

std::string ArcTypeDescriptionFor(ArcType t, int splitPart)
{
    std::string d = ArcTypeDescription(t);
    if (splitPart > 0 && t != ARC_NONE)
    {
        char b[48];
        StrFormat(b, sizeof(b), " dividido (parte %d)", splitPart);
        d += b;
    }
    return d;
}

u32 ArcTypeColor(ArcType t)
{
    switch (t)
    {
    case ARC_ZIP: return 0xFF3F86F0;   case ARC_7Z:  return 0xFF2DBE6C;
    case ARC_RAR: return 0xFFA463F2;   case ARC_TAR: case ARC_TGZ: return 0xFFF07A32;
    case ARC_GZ:  return 0xFFE0A030;   default:      return 0xFFA9B4C2;
    }
}

std::string RarFirstVolume(const std::string& path)
{
    // "name.partNN.rar" with NN > 1 -> "name.part1.rar" (same digit count)
    if (!EndsWithNoCase(path, ".rar")) return path;
    size_t end = path.size() - 4, p = end;
    while (p > 0 && isdigit((unsigned char)path[p - 1])) --p;
    if (p == end || p < 5 || !EndsWithNoCase(path.substr(0, p), ".part")) return path;
    std::string digits(end - p, '0');
    digits[digits.size() - 1] = '1';
    std::string first = path.substr(0, p) + digits + ".rar";
    bool isDir = false;
    return Plat::Exists(first, &isDir) ? first : path;
}

// FATX: max 42 characters, limited character set
std::string FatxSafeName(const std::string& in, bool* changed)
{
    static const char* ok = "!#$%&'()-.@[]^_`{}~ ";
    std::string s;
    for (size_t i = 0; i < in.size(); ++i)
    {
        unsigned char ch = (unsigned char)in[i];
        if (ch >= 0x80)                         // UTF-8 sequence -> one '_'
        {
            while (i + 1 < in.size() && ((unsigned char)in[i + 1] & 0xC0) == 0x80) ++i;
            s += '_';
        }
        else if (isalnum(ch) || (ch && strchr(ok, ch)))
            s += (char)ch;
        else
            s += '_';
    }
    while (!s.empty() && (s[s.size() - 1] == ' ' || s[s.size() - 1] == '.')) s.erase(s.size() - 1);
    while (!s.empty() && s[0] == ' ') s.erase(0, 1);
    if (s.empty() || s == "." || s == "..") s = "_";

    if (s.size() > 42)
    {
        size_t dot = s.find_last_of('.');
        std::string ext = (dot != std::string::npos && s.size() - dot <= 10) ? s.substr(dot) : "";
        s = s.substr(0, 42 - ext.size() - 1) + "~" + ext;
    }
    if (changed) *changed = (s != in);
    return s;
}

// ------------------------------------------------------------- job state

void Job_SetTotals(ExtractJob* j, u64 bytes, int files) { j->bytesTotal = bytes; j->filesTotal = files; }

void Job_SetCurrent(ExtractJob* j, const std::string& name)
{
    Plat::MutexLock(j->mutex);
    j->current = name;
    Plat::MutexUnlock(j->mutex);
}

std::string Job_Current(ExtractJob* j)
{
    Plat::MutexLock(j->mutex);
    std::string s = j->current;
    Plat::MutexUnlock(j->mutex);
    return s;
}

std::string Job_Error(ExtractJob* j)
{
    Plat::MutexLock(j->mutex);
    std::string s = j->error;
    Plat::MutexUnlock(j->mutex);
    return s;
}

void Job_Fail(ExtractJob* j, const char* fmt, ...)
{
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
#ifdef _MSC_VER
    _vsnprintf_s(buf, sizeof(buf), _TRUNCATE, fmt, ap);
#else
    vsnprintf(buf, sizeof(buf), fmt, ap);
#endif
    va_end(ap);
    Plat::MutexLock(j->mutex);
    if (j->error.empty()) j->error = buf;
    Plat::MutexUnlock(j->mutex);
    Plat::Log("Erro de extracao: %s", buf);
}

bool Job_CheckSpace(ExtractJob* j, u64 needed)
{
    u64 freeB = 0, total = 0;
    std::string root = j->outDir.substr(0, j->outDir.find(':') + 2);   // "Hdd:\"
    if (!Plat::FreeSpace(root, &freeB, &total))
        return true;                                   // unknown -> try anyway
    if (needed + 1024 * 1024 <= freeB)
        return true;
    Job_Fail(j, "Espaço livre insuficiente: precisa de %s, só há %s livres.",
             FormatBytes(needed).c_str(), FormatBytes(freeB).c_str());
    return false;
}

// O teclado da plataforma xsdk converte UTF-8 para UTF-16.
static bool AskPassword(std::string& password, volatile bool& waiting, const char* archiveName)
{
    waiting = true;
    std::string pw;
    char desc[256];
    StrFormat(desc, sizeof(desc), "%s está protegido por senha. Digite a senha.", archiveName);
    bool ok = Plat::PromptText("Senha do arquivo", desc, pw, true);
    waiting = false;
    if (!ok || pw.empty()) return false;
    password = pw;
    return true;
}

bool Job_AskPassword(ExtractJob* j, const char* archiveName)
{
    return AskPassword(j->password, j->waitingForInput, archiveName);
}

bool List_AskPassword(ListJob* j, const char* archiveName)
{
    return AskPassword(j->password, j->waitingForInput, archiveName);
}

bool EqualsNoCase(const std::string& a, const std::string& b)
{
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i)
        if (tolower((unsigned char)a[i]) != tolower((unsigned char)b[i])) return false;
    return true;
}

bool Job_EntryWanted(ExtractJob* j, const std::string& entryName)
{
    if (j->onlyEntry.empty()) return true;
    std::string only = j->onlyEntry;
    while (!only.empty() && (only[only.size() - 1] == '/' || only[only.size() - 1] == '\\'))
        only.erase(only.size() - 1);
    std::string name = entryName;
    while (!name.empty() && (name[name.size() - 1] == '/' || name[name.size() - 1] == '\\'))
        name.erase(name.size() - 1);
    if (name == only) return true;
    // pasta escolhida: entra tudo que está dentro dela
    return name.size() > only.size() && name.compare(0, only.size(), only) == 0 &&
           (name[only.size()] == '/' || name[only.size()] == '\\');
}

static bool MakeDirs(ExtractJob* j, const std::string& path)
{
    if (j->madeDirs.count(path)) return true;
    // create each level below the drive root
    size_t start = path.find(":\\");
    start = (start == std::string::npos) ? 0 : start + 2;
    for (size_t i = start; i <= path.size(); ++i)
        if (i == path.size() || path[i] == '\\')
        {
            std::string part = path.substr(0, i);
            if (part.size() > start && !j->madeDirs.count(part))
            {
                Plat::CreateDir(part);
                j->madeDirs.insert(part);
            }
        }
    bool isDir = false;
    return Plat::Exists(path, &isDir) && isDir;
}

bool Job_OutputPath(ExtractJob* j, const std::string& entryName, bool isDir, std::string& outPath)
{
    // split on / and \, refuse anything that climbs out of outDir
    std::vector<std::string> parts;
    std::string cur;
    for (size_t i = 0; i <= entryName.size(); ++i)
    {
        char ch = i < entryName.size() ? entryName[i] : '/';
        if (ch == '/' || ch == '\\')
        {
            if (cur == "..") { j->skipped++; return false; }
            if (!cur.empty() && cur != ".") parts.push_back(cur);
            cur.clear();
        }
        else cur += ch;
    }
    if (parts.empty()) return false;
    if (parts[0].size() >= 2 && parts[0][1] == ':' && isalpha((unsigned char)parts[0][0]))
    { j->skipped++; return false; }                       // absolute "C:\..." path

    std::string path = j->outDir;
    for (size_t i = 0; i < parts.size(); ++i)
    {
        bool changed = false;
        path = PathJoin(path, FatxSafeName(parts[i], &changed));
        if (changed && i == parts.size() - 1) j->renamed++;
    }
    if (!MakeDirs(j, isDir ? path : PathParent(path)))
    {
        Job_Fail(j, "Não foi possível criar a pasta %s", PathParent(path).c_str());
        return false;
    }
    outPath = path;
    return true;
}

// ------------------------------------------------------------- buffered I/O

// v7: buffers de 256 KiB de novo para velocidade (menos cópias e menos
// flushes). A defesa da v5 continua onde importa: cada chamada ao kernel
// segue limitada a 64 KiB na camada de plataforma do Xbox, e o retry de
// item do Fmt_Zip segue em 16 KiB. A causa real da falha da v4/v5 era o
// laço do inflate (corrigido na v6), não o tamanho do buffer.
static const unsigned kOutBuf = 256 * 1024;
static const unsigned kInBuf  = 256 * 1024;

bool Out_Open(ExtractJob* j, OutFile& o, const std::string& path)
{
    o.h = Plat::FileCreate(path);
    if (!o.h) { Job_Fail(j, "Não foi possível criar %s", PathName(path).c_str()); return false; }
    o.buf = new u8[kOutBuf];
    o.used = 0;
    o.ok = true;
    return true;
}

static bool Out_Flush(ExtractJob* j, OutFile& o)
{
    if (o.used && o.ok)
    {
        if (!Plat::FileWrite(o.h, o.buf, o.used))
        {
            o.ok = false;
            Job_Fail(j, "Falha ao gravar (disco cheio ou unidade removida?)");
        }
    }
    o.used = 0;
    return o.ok;
}

bool Out_Write(ExtractJob* j, OutFile& o, const void* data, unsigned n)
{
    const u8* p = (const u8*)data;
    if (!j->progressFromInput) j->bytesDone += n;
    while (n && o.ok)
    {
        unsigned k = kOutBuf - o.used;
        if (k > n) k = n;
        memcpy(o.buf + o.used, p, k);
        o.used += k; p += k; n -= k;
        if (o.used == kOutBuf && !Out_Flush(j, o)) return false;
    }
    if (j->cancel) return false;
    return o.ok;
}

bool Out_Close(ExtractJob* j, OutFile& o, bool keep)
{
    bool ok = keep ? Out_Flush(j, o) : false;
    if (o.h) Plat::FileClose(o.h);
    delete[] o.buf;
    o.h = 0; o.buf = 0;
    return ok;
}

// Leitura crua da fonte (arquivo único ou partes concatenadas), a partir
// de f.rawPos. Devolve bytes lidos; 0 = fim, -1 = erro.
static int InFile_RawRead(InFile& f, void* dst, unsigned n)
{
    int r = f.split ? Split_Read(f.split, dst, n) : Plat::FileRead(f.h, dst, n);
    if (r > (int)n) r = -1;      // retorno impossível: não confiar no buffer
    if (r > 0) f.rawPos += r;
    if (r < 0 && f.error.empty() && f.split) f.error = Split_Error(f.split);
    return r;
}

bool InFile_Open(InFile& f, const std::string& path)
{
    f.h = 0;
    f.split = 0;
    f.buf = 0;
    f.pos = f.len = 0;
    f.bufStart = f.rawPos = 0;
    f.fileSize = 0;
    f.rawChunk = 0;
    f.error.clear();
    if (SplitPartNumber(PathName(path)) > 0)
    {
        // dividido bruto: lê as partes .001..NNN como um arquivo só.
        // Tocar numa parte .002+ redireciona para a .001 (Split_Open).
        f.split = Split_Open(path, &f.error);
        if (!f.split) return false;
        f.fileSize = Split_Size(f.split);
    }
    else
    {
        f.h = Plat::FileOpenRead(path);
        if (!f.h) return false;
        f.fileSize = Plat::FileSize(f.h);
    }
    f.buf = new u8[kInBuf];
    return true;
}

int InFile_Read(InFile& f, void* dst, unsigned n)
{
    u8* d = (u8*)dst;
    unsigned got = 0;
    while (got < n)
    {
        if (f.pos == f.len)
        {
            if (n - got >= kInBuf)                    // big read: bypass buffer
            {
                int r = InFile_RawRead(f, d + got, n - got);
                if (r <= 0) break;
                got += (unsigned)r;
                f.pos = f.len = 0;
                f.bufStart = f.rawPos;
                continue;
            }
            f.bufStart = f.rawPos;
            unsigned want = kInBuf;
            if (f.rawChunk && f.rawChunk < want) want = f.rawChunk;
            int r = InFile_RawRead(f, f.buf, want);
            if (r <= 0) break;
            f.pos = 0; f.len = (unsigned)r;
        }
        unsigned k = f.len - f.pos;
        if (k > n - got) k = n - got;
        memcpy(d + got, f.buf + f.pos, k);
        f.pos += k; got += k;
    }
    return (int)got;
}

s64 InFile_Tell(InFile& f) { return f.bufStart + (s64)f.pos; }

void InFile_SetRawChunk(InFile& f, unsigned n) { f.rawChunk = n; }

bool InFile_Seek(InFile& f, s64 pos)
{
    if (pos < 0) return false;
    if (pos >= f.bufStart && pos <= f.bufStart + (s64)f.len)   // inside buffer
    {
        f.pos = (unsigned)(pos - f.bufStart);
        return true;
    }
    bool ok = f.split ? Split_Seek(f.split, pos, 0) : Plat::FileSeek(f.h, pos, 0);
    if (ok)
    {
        f.pos = f.len = 0;
        f.bufStart = f.rawPos = pos;
    }
    return ok;
}

void InFile_Close(InFile& f)
{
    if (f.h) Plat::FileClose(f.h);
    if (f.split) Split_Close(f.split);
    delete[] f.buf;
    f.h = 0; f.split = 0; f.buf = 0;
}

// ------------------------------------------------------------- thread

// Num dividido, a falha mais provável é cópia incompleta (a última parte
// nem chegou, então não há lacuna para detectar na abertura). Se o erro do
// formato ainda não fala das partes, acrescenta a dica.
static std::string SplitHint(const std::string& archivePath, const std::string& error)
{
    if (SplitPartNumber(PathName(archivePath)) == 0) return error;
    if (error.find("parte") != std::string::npos) return error;
    std::string e = error;
    if (!e.empty() && e[e.size() - 1] != '.') e += ".";
    e += " Confira se todas as partes do arquivo dividido (.001, .002...) "
         "foram copiadas para esta pasta.";
    return e;
}

static unsigned JobThread(void* arg)
{
    ExtractJob* j = (ExtractJob*)arg;
    bool ok = false;
    switch (j->type)
    {
    case ARC_ZIP: ok = Extract_Zip(j); break;
    case ARC_TAR: ok = Extract_Tar(j, false); break;
    case ARC_TGZ: ok = Extract_Tar(j, true); break;
    case ARC_GZ:  ok = Extract_Gz(j); break;
    case ARC_7Z:  ok = Extract_7z(j); break;
    case ARC_RAR: ok = Extract_Rar(j); break;
    default: Job_Fail(j, "Tipo de arquivo compactado não suportado"); break;
    }
    if (j->cancel) ok = false;
    if (ok && j->filesDone == 0 && j->filesTotal == 0 && j->madeDirs.empty())
    {
        Job_Fail(j, "Nenhum arquivo encontrado \xE2\x80\x94 o compactado está vazio ou danificado");
        ok = false;
    }
    if (!ok && !j->cancel && Job_Error(j).empty())
        Job_Fail(j, j->testOnly ? "O teste do arquivo falhou" : "A extração falhou");
    if (!ok && !j->cancel)
    {
        Plat::MutexLock(j->mutex);
        j->error = SplitHint(j->archivePath, j->error);
        Plat::MutexUnlock(j->mutex);
    }
    j->success = ok;
    j->endMs = Plat::TickMs();
    j->finished = true;
    return 0;
}

static ExtractJob* Job_StartMode(const std::string& archive, const std::string& outDir,
                                 ArcType type, const std::string& onlyEntry, bool testOnly)
{
    ExtractJob* j = new ExtractJob();
    j->archivePath = archive;
    j->outDir = outDir;
    j->type = type;
    j->testOnly = testOnly;
    j->onlyEntry = onlyEntry;
    j->bytesDone = j->bytesTotal = 0;
    j->filesDone = j->filesTotal = 0;
    j->cancel = j->finished = j->waitingForInput = false;
    j->progressFromInput = false;
    j->success = false;
    j->skipped = j->renamed = j->damaged = 0;
    j->startMs = j->endMs = Plat::TickMs();
    j->mutex = Plat::MutexCreate();
    j->thread = Plat::ThreadStart(JobThread, j);
    return j;
}

ExtractJob* Job_Start(const std::string& archive, const std::string& outDir, ArcType type,
                      const std::string& onlyEntry)
{
    return Job_StartMode(archive, outDir, type, onlyEntry, false);
}

ExtractJob* Job_StartTest(const std::string& archive, ArcType type)
{
    return Job_StartMode(archive, std::string(), type, std::string(), true);
}

void Job_Free(ExtractJob* j)
{
    if (!j) return;
    j->cancel = true;
    if (j->thread) Plat::ThreadJoin(j->thread);
    Plat::MutexFree(j->mutex);
    delete j;
}

// ------------------------------------------------------------- listagem

static unsigned ListThread(void* arg)
{
    ListJob* j = (ListJob*)arg;
    bool ok = false;
    switch (j->type)
    {
    case ARC_ZIP: ok = List_Zip(j); break;
    case ARC_TAR: ok = List_Tar(j, false); break;
    case ARC_TGZ: ok = List_Tar(j, true); break;
    case ARC_GZ:  ok = List_Gz(j); break;
    case ARC_7Z:  ok = List_7z(j); break;
    case ARC_RAR: ok = List_Rar(j); break;
    default: j->error = "Tipo de arquivo compactado não suportado"; break;
    }
    if (j->cancel) ok = false;
    if (!ok && !j->cancel && j->error.empty())
        j->error = "Não foi possível ler o conteúdo deste arquivo";
    if (!ok && !j->cancel)
        j->error = SplitHint(j->archivePath, j->error);
    j->success = ok;
    j->finished = true;
    return 0;
}

ListJob* List_Start(const std::string& archive, ArcType type)
{
    ListJob* j = new ListJob();
    j->archivePath = archive;
    j->type = type;
    j->cancel = j->finished = j->waitingForInput = false;
    j->success = false;
    j->thread = Plat::ThreadStart(ListThread, j);
    return j;
}

void List_Free(ListJob* j)
{
    if (!j) return;
    j->cancel = true;
    if (j->thread) Plat::ThreadJoin(j->thread);
    delete j;
}
