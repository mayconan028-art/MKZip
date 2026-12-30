// Platform_Linux.cpp - Plat:: simulada para os testes no PC.
// Os caminhos "Hdd:\pasta\arq" viram $SE7EN_TEST_ROOT/Hdd/pasta/arq.
// O teclado na tela (PromptText) devolve $SE7EN_PROMPT_ANSWER, se existir.
#include "Platform.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <errno.h>
#include <time.h>
#include <unistd.h>
#include <dirent.h>
#include <pthread.h>
#include <map>
#include <sys/stat.h>
#include <sys/statvfs.h>

static std::string Root()
{
    const char* r = getenv("SE7EN_TEST_ROOT");
    return r && *r ? r : "/tmp/se7enzip-test-root";
}

static std::string Real(const std::string& path)
{
    size_t colon = path.find(':');
    std::string drive, rest;
    if (colon != std::string::npos && path.find('\\') > colon)
    {
        drive = path.substr(0, colon);
        rest = path.substr(colon + 1);
    }
    else
        rest = path;
    for (size_t i = 0; i < rest.size(); ++i)
        if (rest[i] == '\\') rest[i] = '/';
    std::string out = Root();
    if (!drive.empty()) out += "/" + drive;
    if (!rest.empty() && rest[0] != '/') out += "/";
    out += rest;
    while (out.size() > 1 && out[out.size() - 1] == '/') out.erase(out.size() - 1);
    return out;
}

namespace Plat
{

// Injeção de falha só para teste (v5): SE7EN_TEST_FLIP_ONCE="trecho:offset"
// inverte um byte na primeira leitura que cobrir esse offset de um arquivo
// cujo caminho contenha o trecho. Simula a leitura ruim transitória do
// console que o retry do Fmt_Zip precisa vencer.
static std::map<FILE*, std::string> s_paths;
static bool s_flipUsed = false;
static std::string s_flipSpec;   // trocar a especificação rearma a injeção

void* FileOpenRead(const std::string& path)
{
    FILE* f = fopen(Real(path).c_str(), "rb");
    if (f) s_paths[f] = path;
    return f;
}
void* FileCreate(const std::string& path)   { return fopen(Real(path).c_str(), "wb"); }
void* FileOpenAppend(const std::string& path) { return fopen(Real(path).c_str(), "ab"); }

// Módulo simulado: SE7EN_TEST_MODULE_PATH diz onde o "default.xex"
// está (ex.: "Hdd:\\OndeEuQuiser\\MeuMKZip\\default.xex"); sem ele,
// game: (pasta de onde o título foi lançado), como no console.
std::string ModulePath()
{
    const char* m = getenv("SE7EN_TEST_MODULE_PATH");
    return m && *m ? std::string(m) : std::string("Game:\\default.xex");
}

int FileRead(void* f, void* buf, unsigned n)
{
    long pos = ftell((FILE*)f);
    size_t r = fread(buf, 1, n, (FILE*)f);
    if (r == 0 && ferror((FILE*)f)) return -1;
    const char* spec = getenv("SE7EN_TEST_FLIP_ONCE");
    if (spec && s_flipSpec != spec) { s_flipSpec = spec; s_flipUsed = false; }
    if (spec && !s_flipUsed && pos >= 0)
    {
        std::string s = spec;
        size_t colon = s.find_last_of(':');
        if (colon != std::string::npos)
        {
            long off = atol(s.c_str() + colon + 1);
            std::map<FILE*, std::string>::const_iterator it = s_paths.find((FILE*)f);
            if (it != s_paths.end() &&
                it->second.find(s.substr(0, colon)) != std::string::npos &&
                off >= pos && off < pos + (long)r)
            {
                ((unsigned char*)buf)[off - pos] ^= 0xFF;
                s_flipUsed = true;
            }
        }
    }
    return (int)r;
}

bool FileWrite(void* f, const void* buf, unsigned n)
{
    return fwrite(buf, 1, n, (FILE*)f) == n;
}

bool FileSeek(void* f, s64 pos, int origin)
{
    return fseeko((FILE*)f, (off_t)pos, origin == 0 ? SEEK_SET : origin == 1 ? SEEK_CUR : SEEK_END) == 0;
}

s64 FileTell(void* f) { return (s64)ftello((FILE*)f); }

s64 FileSize(void* f)
{
    struct stat st;
    if (fstat(fileno((FILE*)f), &st) != 0) return 0;
    return (s64)st.st_size;
}

void FileClose(void* f)
{
    if (f) { s_paths.erase((FILE*)f); fclose((FILE*)f); }
}

bool CreateDir(const std::string& path)
{
    if (mkdir(Real(path).c_str(), 0777) == 0) return true;
    struct stat st;
    return stat(Real(path).c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

bool DeleteFile(const std::string& path) { return unlink(Real(path).c_str()) == 0; }
bool DeleteDir(const std::string& path)  { return rmdir(Real(path).c_str()) == 0; }

bool RenameFile(const std::string& from, const std::string& to)
{
    struct stat st;
    if (stat(Real(to).c_str(), &st) == 0) return false;   // destino existe
    return rename(Real(from).c_str(), Real(to).c_str()) == 0;
}

bool Exists(const std::string& path, bool* isDir)
{
    struct stat st;
    if (stat(Real(path).c_str(), &st) != 0) return false;
    if (isDir) *isDir = S_ISDIR(st.st_mode);
    return true;
}

bool ListDir(const std::string& dir, std::vector<DirEntry>& out)
{
    DIR* d = opendir(Real(dir).c_str());
    if (!d) return false;
    while (dirent* e = readdir(d))
    {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        std::string full = Real(dir) + "/" + e->d_name;
        struct stat st;
        if (stat(full.c_str(), &st) != 0) continue;
        DirEntry de;
        de.name = e->d_name;
        de.isDir = S_ISDIR(st.st_mode);
        de.size = de.isDir ? 0 : (u64)st.st_size;
        de.mtime = ((u64)st.st_mtime + 11644473600ULL) * 10000000ULL;
        out.push_back(de);
    }
    closedir(d);
    return true;
}

bool FreeSpace(const std::string& root, u64* freeBytes, u64* totalBytes)
{
    struct statvfs v;
    if (statvfs(Real(root).c_str(), &v) != 0) return false;
    *freeBytes = (u64)v.f_bavail * v.f_frsize;
    *totalBytes = (u64)v.f_blocks * v.f_frsize;
    return true;
}

std::string LibPath(const std::string& path) { return Real(path); }
unsigned LastError() { return (unsigned)errno; }
std::string DriveReport() { return "Hdd: ok (teste)"; }

void MountDrives()
{
    mkdir(Root().c_str(), 0777);
    mkdir((Root() + "/Hdd").c_str(), 0777);
}

unsigned TickMs()
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (unsigned)(ts.tv_sec * 1000 + ts.tv_nsec / 1000000);
}

void SleepMs(unsigned ms) { usleep(ms * 1000); }

void Log(const char* fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    fprintf(stderr, "[MKZip teste] ");
    vfprintf(stderr, fmt, ap);
    fprintf(stderr, "\n");
    va_end(ap);
}

void FormatFileTime(u64 ft, char* out, int outSize)
{
    time_t t = (time_t)(ft / 10000000ULL - 11644473600ULL);
    struct tm tmv;
    localtime_r(&t, &tmv);
    snprintf(out, outSize, "%04d-%02d-%02d  %02d:%02d",
             tmv.tm_year + 1900, tmv.tm_mon + 1, tmv.tm_mday, tmv.tm_hour, tmv.tm_min);
}

void ClockText(char* out, int outSize)
{
    time_t t = time(0);
    struct tm tmv;
    localtime_r(&t, &tmv);
    snprintf(out, outSize, "%02d:%02d", tmv.tm_hour, tmv.tm_min);
}

bool ReadPad(PadState* pad)
{
    pad->connected = false;
    pad->buttons = 0;
    pad->stickY = 0;
    return false;
}

void ExitToLauncher() {}

static std::string s_lastLaunch;
static u64 s_audioFrames = 0;
bool LaunchTitle(const std::string& path, std::string* error)
{
    (void)error;
    s_lastLaunch = path;
    Log("LaunchTitle (teste): %s", path.c_str());
    return true;
}
std::string LastLaunchPath() { return s_lastLaunch; }
bool AudioOpen() { return true; }
bool AudioWrite(const float* stereo, int frames, volatile bool* stop)
{
    (void)stereo;
    if (stop && *stop) return false;
    s_audioFrames += (u64)frames;
    return true;
}
void AudioClose() {}
u64 AudioFramesWritten() { return s_audioFrames; }

bool PromptText(const char* title, const char* description, std::string& result, bool password)
{
    (void)title; (void)description; (void)password;
    const char* answer = getenv("SE7EN_PROMPT_ANSWER");
    if (!answer) return false;
    result = answer;
    return true;
}

bool PromptTextWithDefault(const char* title, const char* description,
                           const std::string& initial, std::string& result)
{
    (void)initial;
    return PromptText(title, description, result, false);
}

bool KeyboardOpen() { return false; }

// ---- threads ----
struct ThreadBox { ThreadFn fn; void* arg; };

static void* ThreadMain(void* p)
{
    ThreadBox box = *(ThreadBox*)p;
    delete (ThreadBox*)p;
    box.fn(box.arg);
    return 0;
}

void* ThreadStart(ThreadFn fn, void* arg)
{
    pthread_t* t = new pthread_t;
    ThreadBox* box = new ThreadBox;
    box->fn = fn;
    box->arg = arg;
    if (pthread_create(t, 0, ThreadMain, box) != 0)
    {
        delete t;
        delete box;
        return 0;
    }
    return t;
}

void ThreadJoin(void* t)
{
    if (!t) return;
    pthread_join(*(pthread_t*)t, 0);
    delete (pthread_t*)t;
}

void* MutexCreate()
{
    pthread_mutex_t* m = new pthread_mutex_t;
    pthread_mutex_init(m, 0);
    return m;
}
void MutexLock(void* m)   { pthread_mutex_lock((pthread_mutex_t*)m); }
void MutexUnlock(void* m) { pthread_mutex_unlock((pthread_mutex_t*)m); }
void MutexFree(void* m)
{
    pthread_mutex_destroy((pthread_mutex_t*)m);
    delete (pthread_mutex_t*)m;
}

} // namespace Plat
