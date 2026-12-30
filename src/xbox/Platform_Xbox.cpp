// Platform_Xbox.cpp - Platform.h for the Xbox 360, on the open xsdk toolchain.
//
// No XDK and no Win32: files go through the kernel's Nt* calls declared in
// xsdk/kernel.h, the pad and the on-screen keyboard through XAM, threads
// through xsdk_thread_create_on. O único log é o MKZip.log na pasta
// do próprio app (Log.cpp, a partir de Plat::ModulePath): Plat::Log é
// no-op e o log automático do xsdk (default.log) é desligado com
// --wrap no link, porque ele poderia cair na raiz do HD/USB.
// Paths keep the app's form ("Hdd:\Pasta\arquivo");
// the known drives are translated to their kernel device paths here, and
// MountDrives also creates the "\??\Hdd:" style symbolic links so anything
// else in the title (the UnRAR shim, newlib) can use the same names.
#include "../Platform.h"

#include <errno.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/times.h>
#include <time.h>

#include "xsdk/audio.h"
#include "xsdk/kernel.h"
#include "xsdk/log.h"
#include "xsdk/thread.h"
#include "xsdk/xam.h"

namespace
{

// FILE_SHARE_DELETE is NT's value; xsdk/kernel.h names only read/write.
const unsigned kShareAll = FILE_SHARE_READ | FILE_SHARE_WRITE | 0x00000004;

unsigned s_lastError = 0;

struct DriveMap
{
    const char* name;    // "Hdd" (the app writes "Hdd:\...")
    const char* device;  // kernel device path, no trailing backslash
};

const DriveMap kDrives[] = {
    { "Hdd",  "\\Device\\Harddisk0\\Partition1" },
    { "Usb0", "\\Device\\Mass0" },
    { "Usb1", "\\Device\\Mass1" },
    { "Usb2", "\\Device\\Mass2" },
    { "Dvd",  "\\Device\\Cdrom0" },
};
const int kDriveCount = (int)(sizeof(kDrives) / sizeof(kDrives[0]));

bool EqualNoCase(const char* a, const char* b, size_t n)
{
    for (size_t i = 0; i < n; ++i)
    {
        char ca = a[i], cb = b[i];
        if (ca >= 'A' && ca <= 'Z') ca = (char)(ca - 'A' + 'a');
        if (cb >= 'A' && cb <= 'Z') cb = (char)(cb - 'A' + 'a');
        if (ca != cb) return false;
    }
    return true;
}

// App path -> kernel path plus the root_directory its OBJECT_ATTRIBUTES needs.
// Known drives become device paths (root 0); any other "Name:\..." path is
// handed to the kernel's DOS devices as written; a relative path is taken
// from game:\ (the folder the title was launched from). A drive root keeps
// its trailing backslash, which the device root needs to open as a folder;
// other trailing backslashes are dropped.
void KernelPath(const std::string& path, std::string& out, HANDLE& root)
{
    std::string p = path;
    for (size_t i = 0; i < p.size(); ++i)
        if (p[i] == '/') p[i] = '\\';

    size_t colon = p.find(':');
    size_t slash = p.find('\\');
    if (colon != std::string::npos && (slash == std::string::npos || colon < slash))
    {
        std::string drive = p.substr(0, colon);
        std::string rest = p.substr(colon + 1);
        while (!rest.empty() && rest[0] == '\\') rest.erase(0, 1);
        bool known = false;
        for (int i = 0; i < kDriveCount; ++i)
        {
            if (drive.size() == strlen(kDrives[i].name) &&
                EqualNoCase(drive.c_str(), kDrives[i].name, drive.size()))
            {
                out = std::string(kDrives[i].device) + "\\" + rest;
                root = 0;
                known = true;
                break;
            }
        }
        if (!known)
        {
            // Not a known drive: "game:\...", "Hdd1:\..." and the like.
            out = drive + ":\\" + rest;
            root = OB_DOS_DEVICES;
        }
    }
    else if (!p.empty() && p[0] == '\\')
    {
        out = p;                       // already a device path
        root = 0;
    }
    else
    {
        out = std::string("game:\\") + p;
        root = OB_DOS_DEVICES;
    }

    // Drop a trailing backslash, but keep a root's ("...\Partition1\", "game:\").
    while (out.size() > 1 && out[out.size() - 1] == '\\')
    {
        std::string trimmed = out.substr(0, out.size() - 1);
        bool isRoot = trimmed.size() >= 2 && trimmed[trimmed.size() - 1] == ':';
        for (int i = 0; i < kDriveCount && !isRoot; ++i)
            isRoot = trimmed == kDrives[i].device;
        if (isRoot) break;
        out = trimmed;
    }
}

bool IsDriveRoot(const std::string& path)
{
    std::string p = path;
    while (!p.empty() && (p[p.size() - 1] == '\\' || p[p.size() - 1] == '/'))
        p.erase(p.size() - 1);
    return p.size() >= 2 && p[p.size() - 1] == ':' && p.find('\\') == std::string::npos &&
           p.find('/') == std::string::npos;
}

NTSTATUS OpenKernel(const std::string& path, unsigned access, unsigned disposition,
                    unsigned options, unsigned share, HANDLE* handle)
{
    std::string kernel;
    HANDLE root = 0;
    KernelPath(path, kernel, root);
    ANSI_STRING name;
    name.length = (uint16_t)kernel.size();
    name.maximum_length = (uint16_t)(kernel.size() + 1);
    name.pointer = kernel.c_str();
    OBJECT_ATTRIBUTES attributes;
    attributes.root_directory = root;
    attributes.name = &name;
    attributes.attributes = 0;
    IO_STATUS_BLOCK io;
    return NtCreateFile(handle, access | SYNCHRONIZE, &attributes, &io, NULL,
                        FILE_ATTRIBUTE_NORMAL, share, disposition,
                        options | FILE_SYNCHRONOUS_IO_NONALERT);
}

// A drive root is reachable only if the device answers: its volume size, or
// a directory listing (an empty folder answers STATUS_NO_SUCH_FILE). Just
// opening the root is not proof, as an empty DVD drive can open and still
// have no disc.
bool RootAvailable(const std::string& rootPath)
{
    HANDLE h = 0;
    NTSTATUS st = OpenKernel(rootPath, GENERIC_READ, FILE_OPEN, FILE_DIRECTORY_FILE,
                             FILE_SHARE_READ | FILE_SHARE_WRITE, &h);
    if (!NT_SUCCESS(st))
    {
        s_lastError = (unsigned)st;
        return false;
    }
    FILE_FS_SIZE_INFORMATION size;
    IO_STATUS_BLOCK io;
    st = NtQueryVolumeInformationFile(h, &io, &size, sizeof(size), FILE_FS_SIZE_INFORMATION_CLASS);
    if (!NT_SUCCESS(st))
    {
        // No volume answer (a disc?): one directory entry decides.
        static const ANSI_STRING all = { 1, 2, "*" };
        char buffer[sizeof(FILE_DIRECTORY_INFORMATION) + 256];
        memset(buffer, 0, sizeof(buffer));
        st = NtQueryDirectoryFile(h, 0, NULL, NULL, &io,
                                  (FILE_DIRECTORY_INFORMATION*)buffer, sizeof(buffer), &all, 1);
        if (st == STATUS_NO_MORE_FILES || st == STATUS_NO_SUCH_FILE)
            st = STATUS_SUCCESS;       // present, just empty
    }
    NtClose(h);
    if (!NT_SUCCESS(st)) s_lastError = (unsigned)st;
    return NT_SUCCESS(st);
}

struct PlatFile
{
    HANDLE h;
    s64    pos;
};

NTSTATUS QueryInfo(HANDLE h, FILE_NETWORK_OPEN_INFORMATION* info)
{
    IO_STATUS_BLOCK io;
    return NtQueryInformationFile(h, &io, info, sizeof(*info),
                                  FILE_NETWORK_OPEN_INFORMATION_CLASS);
}

// Delete one file (FILE_NON_DIRECTORY_FILE) or one folder
// (FILE_DIRECTORY_FILE; the kernel refuses a folder that is not empty).
bool DeleteCommon(const std::string& path, unsigned options)
{
    HANDLE h = 0;
    NTSTATUS st = OpenKernel(path, DELETE, FILE_OPEN, options, kShareAll, &h);
    if (!NT_SUCCESS(st))
    {
        s_lastError = (unsigned)st;
        return false;
    }
    FILE_DISPOSITION_INFORMATION disposition;
    disposition.delete_file = 1;
    IO_STATUS_BLOCK io;
    st = NtSetInformationFile(h, &io, &disposition, sizeof(disposition),
                              FILE_DISPOSITION_INFORMATION_CLASS);
    NTSTATUS closeSt = NtClose(h);     // the deletion lands at the last close
    if (!NT_SUCCESS(st)) s_lastError = (unsigned)st;
    else if (!NT_SUCCESS(closeSt)) s_lastError = (unsigned)closeSt;
    return NT_SUCCESS(st) && NT_SUCCESS(closeSt);
}

// UTF-8 (with a Latin-1 fallback for stray bytes) -> UTF-16, for XAM's dialogs.
void ToWide(const char* in, uint16_t* out, int outChars)
{
    int o = 0;
    const unsigned char* s = (const unsigned char*)(in ? in : "");
    while (*s && o + 1 < outChars)
    {
        unsigned cp;
        if (*s < 0x80) cp = *s++;
        else if ((*s & 0xE0) == 0xC0 && (s[1] & 0xC0) == 0x80)
        {
            cp = ((*s & 0x1F) << 6) | (s[1] & 0x3F);
            s += 2;
        }
        else if ((*s & 0xF0) == 0xE0 && (s[1] & 0xC0) == 0x80 && (s[2] & 0xC0) == 0x80)
        {
            cp = ((*s & 0x0F) << 12) | ((s[1] & 0x3F) << 6) | (s[2] & 0x3F);
            s += 3;
        }
        else cp = *s++;                // not UTF-8: take the byte as Latin-1
        if (cp >= 0x10000)
        {
            if (o + 2 >= outChars) break;
            cp -= 0x10000;
            out[o++] = (uint16_t)(0xD800 + (cp >> 10));
            out[o++] = (uint16_t)(0xDC00 + (cp & 0x3FF));
        }
        else out[o++] = (uint16_t)cp;
    }
    out[o] = 0;
}

void FromWide(const uint16_t* in, int inChars, std::string& out)
{
    out.clear();
    for (int i = 0; i < inChars && in[i]; ++i)
    {
        unsigned cp = in[i];
        if (cp >= 0xD800 && cp < 0xDC00 && i + 1 < inChars &&
            in[i + 1] >= 0xDC00 && in[i + 1] < 0xE000)
            cp = 0x10000 + ((cp - 0xD800) << 10) + (in[++i] - 0xDC00);
        if (cp < 0x80) out += (char)cp;
        else if (cp < 0x800)
        {
            out += (char)(0xC0 | (cp >> 6));
            out += (char)(0x80 | (cp & 63));
        }
        else if (cp < 0x10000)
        {
            out += (char)(0xE0 | (cp >> 12));
            out += (char)(0x80 | ((cp >> 6) & 63));
            out += (char)(0x80 | (cp & 63));
        }
        else
        {
            out += (char)(0xF0 | (cp >> 18));
            out += (char)(0x80 | ((cp >> 12) & 63));
            out += (char)(0x80 | ((cp >> 6) & 63));
            out += (char)(0x80 | (cp & 63));
        }
    }
}

} // namespace

namespace Plat
{

// ------------------------------------------------------------------ files

void* FileOpenRead(const std::string& path)
{
    HANDLE h = 0;
    NTSTATUS st = OpenKernel(path, GENERIC_READ, FILE_OPEN, FILE_NON_DIRECTORY_FILE,
                             kShareAll, &h);
    if (!NT_SUCCESS(st))
    {
        s_lastError = (unsigned)st;
        return 0;
    }
    PlatFile* f = new PlatFile;
    f->h = h;
    f->pos = 0;
    return f;
}

void* FileCreate(const std::string& path)
{
    HANDLE h = 0;
    NTSTATUS st = OpenKernel(path, GENERIC_WRITE, FILE_OVERWRITE_IF,
                             FILE_NON_DIRECTORY_FILE, kShareAll, &h);
    if (!NT_SUCCESS(st))
    {
        s_lastError = (unsigned)st;
        return 0;
    }
    PlatFile* f = new PlatFile;
    f->h = h;
    f->pos = 0;
    return f;
}

// Append (o MKZip.log): abre se existir, cria se não, e as escritas
// começam no fim atual do arquivo.
void* FileOpenAppend(const std::string& path)
{
    HANDLE h = 0;
    NTSTATUS st = OpenKernel(path, GENERIC_READ | GENERIC_WRITE, FILE_OPEN_IF,
                             FILE_NON_DIRECTORY_FILE, kShareAll, &h);
    if (!NT_SUCCESS(st))
    {
        s_lastError = (unsigned)st;
        return 0;
    }
    PlatFile* f = new PlatFile;
    f->h = h;
    FILE_NETWORK_OPEN_INFORMATION info;
    f->pos = NT_SUCCESS(QueryInfo(h, &info)) ? (s64)info.end_of_file : 0;
    return f;
}

// Caminho do próprio .xex em execução, como o loader deixou em
// ExLoadedImageName (caminho de dispositivo, ex.:
// "\Device\Harddisk0\Partition1\...\default.xex"). É a descoberta
// em tempo de execução da pasta do app: onde a pessoa colocou o
// MKZip, sem pasta padrão. "" se o loader não disse nada (o Log cai
// para game:, a pasta de onde o título foi lançado).
std::string ModulePath()
{
    return ExLoadedImageName ? std::string(ExLoadedImageName) : std::string();
}

// v5: no máximo 64 KiB por chamada ao kernel e retorno conferido. A
// extração de um ZIP dividido de 8,2 GB falhou no console com erro de
// dados no meio do primeiro item (leituras de 256 KiB com offset
// explícito além de 2 GiB dentro da parte); no PC o mesmo código extrai
// um caso sintético equivalente inteiro. Chamada menor + clamp é a
// parte defensiva; o retry do Fmt_Zip cobre uma leitura ruim transitória.
static const unsigned kKernelChunk = 64 * 1024;

int FileRead(void* vf, void* buf, unsigned n)
{
    PlatFile* f = (PlatFile*)vf;
    unsigned done = 0;
    while (done < n)
    {
        unsigned want = n - done;
        if (want > kKernelChunk) want = kKernelChunk;
        uint64_t offset = (uint64_t)f->pos;
        IO_STATUS_BLOCK io;
        io.status = 0; io.information = 0;
        NTSTATUS st = NtReadFile(f->h, 0, NULL, NULL, &io,
                                 (char*)buf + done, want, &offset);
        if (st == STATUS_END_OF_FILE) break;
        if (!NT_SUCCESS(st) || io.information > want)
        {
            s_lastError = (unsigned)st;
            return done ? (int)done : -1;
        }
        if (io.information == 0) break;
        done += io.information;
        f->pos += io.information;
    }
    return (int)done;
}

bool FileWrite(void* vf, const void* buf, unsigned n)
{
    PlatFile* f = (PlatFile*)vf;
    unsigned done = 0;
    while (done < n)
    {
        unsigned want = n - done;
        if (want > kKernelChunk) want = kKernelChunk;
        uint64_t offset = (uint64_t)f->pos;
        IO_STATUS_BLOCK io;
        io.status = 0; io.information = 0;
        NTSTATUS st = NtWriteFile(f->h, 0, NULL, NULL, &io,
                                  (const char*)buf + done, want, &offset);
        if (!NT_SUCCESS(st) || io.information == 0 || io.information > want)
        {
            if (!NT_SUCCESS(st)) s_lastError = (unsigned)st;
            return false;
        }
        done += io.information;
        f->pos += io.information;
    }
    return true;
}

bool FileSeek(void* vf, s64 pos, int origin)
{
    PlatFile* f = (PlatFile*)vf;
    s64 target = pos;
    if (origin == 1) target = f->pos + pos;
    else if (origin == 2)
    {
        s64 size = FileSize(vf);
        if (size < 0) return false;
        target = size + pos;
    }
    if (target < 0) return false;
    f->pos = target;                   // reads/writes carry their offset
    return true;
}

s64 FileTell(void* vf) { return ((PlatFile*)vf)->pos; }

s64 FileSize(void* vf)
{
    FILE_NETWORK_OPEN_INFORMATION info;
    NTSTATUS st = QueryInfo(((PlatFile*)vf)->h, &info);
    if (!NT_SUCCESS(st))
    {
        s_lastError = (unsigned)st;
        return -1;
    }
    return (s64)info.end_of_file;
}

void FileClose(void* vf)
{
    if (!vf) return;
    PlatFile* f = (PlatFile*)vf;
    NtClose(f->h);
    delete f;
}

bool CreateDir(const std::string& path)
{
    HANDLE h = 0;
    NTSTATUS st = OpenKernel(path, GENERIC_READ, FILE_CREATE, FILE_DIRECTORY_FILE,
                             FILE_SHARE_READ | FILE_SHARE_WRITE, &h);
    if (NT_SUCCESS(st))
    {
        NtClose(h);
        return true;
    }
    s_lastError = (unsigned)st;
    if (st == STATUS_OBJECT_NAME_COLLISION)
    {
        bool isDir = false;
        return Exists(path, &isDir) && isDir;   // created or already there
    }
    return false;
}

bool DeleteFile(const std::string& path)
{
    return DeleteCommon(path, FILE_NON_DIRECTORY_FILE);
}

bool DeleteDir(const std::string& path)
{
    return DeleteCommon(path, FILE_DIRECTORY_FILE);
}

bool RenameFile(const std::string& from, const std::string& to)
{
    if (from.size() == to.size() && EqualNoCase(from.c_str(), to.c_str(), from.size()))
        return true;                   // renaming onto itself, any case
    bool isDir = false;
    if (Exists(to, &isDir))
    {
        s_lastError = (unsigned)STATUS_OBJECT_NAME_COLLISION;
        return false;                  // never replaces what is there
    }
    HANDLE h = 0;
    NTSTATUS st = OpenKernel(from, DELETE, FILE_OPEN, 0, kShareAll, &h);
    if (!NT_SUCCESS(st))
    {
        s_lastError = (unsigned)st;
        return false;
    }
    std::string kernelTo;
    HANDLE root = 0;
    KernelPath(to, kernelTo, root);
    FILE_RENAME_INFORMATION rename;
    memset(&rename, 0, sizeof(rename));
    rename.replace_if_exists = 0;
    rename.root_directory = 0;         // the name is a full kernel path
    rename.name.length = (uint16_t)kernelTo.size();
    rename.name.maximum_length = (uint16_t)(kernelTo.size() + 1);
    rename.name.pointer = kernelTo.c_str();
    IO_STATUS_BLOCK io;
    st = NtSetInformationFile(h, &io, &rename, sizeof(rename),
                              FILE_RENAME_INFORMATION_CLASS);
    NTSTATUS closeSt = NtClose(h);
    if (!NT_SUCCESS(st)) s_lastError = (unsigned)st;
    else if (!NT_SUCCESS(closeSt)) s_lastError = (unsigned)closeSt;
    return NT_SUCCESS(st) && NT_SUCCESS(closeSt);
}

bool Exists(const std::string& path, bool* isDir)
{
    if (IsDriveRoot(path))
    {
        bool ok = RootAvailable(path);
        if (isDir) *isDir = ok;
        return ok;
    }
    std::string kernel;
    HANDLE root = 0;
    KernelPath(path, kernel, root);
    ANSI_STRING name;
    name.length = (uint16_t)kernel.size();
    name.maximum_length = (uint16_t)(kernel.size() + 1);
    name.pointer = kernel.c_str();
    OBJECT_ATTRIBUTES attributes;
    attributes.root_directory = root;
    attributes.name = &name;
    attributes.attributes = 0;
    FILE_NETWORK_OPEN_INFORMATION info;
    NTSTATUS st = NtQueryFullAttributesFile(&attributes, &info);
    if (!NT_SUCCESS(st))
    {
        s_lastError = (unsigned)st;
        return false;
    }
    if (isDir) *isDir = (info.attributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
    return true;
}

bool ListDir(const std::string& dir, std::vector<DirEntry>& out)
{
    HANDLE h = 0;
    NTSTATUS st = OpenKernel(dir, GENERIC_READ, FILE_OPEN, FILE_DIRECTORY_FILE,
                             FILE_SHARE_READ | FILE_SHARE_WRITE, &h);
    if (!NT_SUCCESS(st))
    {
        s_lastError = (unsigned)st;
        return false;
    }

    const unsigned kBufferBytes = 32 * 1024;
    std::vector<char> buffer(kBufferBytes);
    static const ANSI_STRING all = { 1, 2, "*" };
    bool restart = true;
    bool ok = true;
    for (;;)
    {
        // A FAT32 USB stick's driver leaves next_entry_offset unwritten, so
        // the buffer starts zeroed every round (as xsdk's readdir does).
        memset(&buffer[0], 0, kBufferBytes);
        IO_STATUS_BLOCK io;
        st = NtQueryDirectoryFile(h, 0, NULL, NULL, &io,
                                  (FILE_DIRECTORY_INFORMATION*)&buffer[0], kBufferBytes,
                                  restart ? &all : NULL, restart ? 1 : 0);
        restart = false;
        if (st == STATUS_NO_MORE_FILES || st == STATUS_NO_SUCH_FILE)
            break;                     // done; an empty folder says so too
        if (!NT_SUCCESS(st) && st != STATUS_BUFFER_OVERFLOW)
        {
            s_lastError = (unsigned)st;
            ok = false;
            break;
        }
        unsigned offset = 0;
        for (;;)
        {
            if (offset + sizeof(FILE_DIRECTORY_INFORMATION) > kBufferBytes) break;
            const FILE_DIRECTORY_INFORMATION* e =
                (const FILE_DIRECTORY_INFORMATION*)(&buffer[0] + offset);
            unsigned nameBytes = e->file_name_length;
            unsigned nameAt = offset + (unsigned)sizeof(FILE_DIRECTORY_INFORMATION);
            if (nameAt + nameBytes > kBufferBytes) break;
            if (nameBytes > 0)
            {
                DirEntry entry;
                entry.name.assign(e->file_name, nameBytes);
                if (entry.name != "." && entry.name != "..")
                {
                    entry.isDir = (e->attributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
                    entry.size = e->end_of_file;
                    entry.mtime = e->last_write_time;
                    out.push_back(entry);
                }
            }
            if (e->next_entry_offset == 0) break;
            offset += e->next_entry_offset;
        }
        if (st == STATUS_BUFFER_OVERFLOW && io.information == 0) break;
    }
    NtClose(h);
    return ok;
}

bool FreeSpace(const std::string& root, u64* freeBytes, u64* totalBytes)
{
    HANDLE h = 0;
    NTSTATUS st = OpenKernel(root, GENERIC_READ, FILE_OPEN, 0,
                             FILE_SHARE_READ | FILE_SHARE_WRITE, &h);
    if (!NT_SUCCESS(st))
    {
        s_lastError = (unsigned)st;
        return false;
    }
    FILE_FS_SIZE_INFORMATION size;
    IO_STATUS_BLOCK io;
    st = NtQueryVolumeInformationFile(h, &io, &size, sizeof(size),
                                      FILE_FS_SIZE_INFORMATION_CLASS);
    NtClose(h);
    if (!NT_SUCCESS(st))
    {
        s_lastError = (unsigned)st;
        return false;
    }
    u64 unit = (u64)size.sectors_per_allocation_unit * size.bytes_per_sector;
    *freeBytes = size.available_allocation_units * unit;
    *totalBytes = size.total_allocation_units * unit;
    return true;
}

std::string LibPath(const std::string& path)
{
    std::string p = path;
    for (size_t i = 0; i < p.size(); ++i) if (p[i] == '\\') p[i] = '/';
    return p;
}

unsigned LastError() { return s_lastError; }

// ------------------------------------------------------------------ system

static std::string s_driveReport;

static void MountOne(const DriveMap& drive)
{
    std::string link = std::string(drive.name) + ":";
    std::string root = link + "\\";
    char line[96];
    if (RootAvailable(root))
    {
        // Already reachable under its name, e.g. mounted by the launcher.
        snprintf(line, sizeof(line), "%s ok", link.c_str());
    }
    else
    {
        std::string linkPath = std::string("\\??\\") + link;
        ANSI_STRING l;
        l.length = (uint16_t)linkPath.size();
        l.maximum_length = (uint16_t)(linkPath.size() + 1);
        l.pointer = linkPath.c_str();
        ANSI_STRING d;
        d.length = (uint16_t)strlen(drive.device);
        d.maximum_length = (uint16_t)(strlen(drive.device) + 1);
        d.pointer = drive.device;
        ObDeleteSymbolicLink(&l);
        NTSTATUS st = ObCreateSymbolicLink(&l, &d);
        if (RootAvailable(root))
            snprintf(line, sizeof(line), "%s montado", link.c_str());
        else if (!NT_SUCCESS(st))
            snprintf(line, sizeof(line), "%s falha ao montar %08X", link.c_str(), (unsigned)st);
        else
            snprintf(line, sizeof(line), "%s ausente (%08X)", link.c_str(), s_lastError);
    }
    if (!s_driveReport.empty()) s_driveReport += "   ";
    s_driveReport += line;
}

std::string DriveReport() { return s_driveReport; }

void MountDrives()
{
    s_driveReport.clear();
    for (int i = 0; i < kDriveCount; ++i)
        MountOne(kDrives[i]);
    Log("Drives: %s", s_driveReport.c_str());
}

unsigned TickMs()
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (unsigned)((u64)ts.tv_sec * 1000 + (unsigned)ts.tv_nsec / 1000000);
}

void SleepMs(unsigned ms) { xsdk_thread_sleep(ms); }

void Log(const char* fmt, ...)
{
    (void)fmt;   // diagnóstico interno não vira arquivo; o log do
                 // usuário é só o MKZip.log (Log.cpp)
}

// O runtime do xsdk abre sozinho um default.log na partida, tentando
// a pasta do .xex e, se ela recusar, a raiz do HD e depois a do USB.
// Estes wraps (link --wrap) desligam isso por completo: o único log
// gerado é o MKZip.log, só na pasta onde o MKZip estiver.
extern "C" {
int __wrap_xsdk_log_open(void) { return 0; }
void __wrap_xsdk_log_write(const char*, ...) {}
void __wrap_xsdk_log_write_bytes(const char*, unsigned) {}
void __wrap_xsdk_log_close(void) {}
}

void FormatFileTime(u64 t, char* out, int size)
{
    if (size <= 0) return;
    out[0] = 0;
    if (t == 0) return;
    // FATX stores local wall-clock time in FILETIME units, so this is a pure
    // calendar conversion with no time-zone shift (as the XDK build did).
    u64 seconds = t / 10000000ULL;
    s64 days = (s64)(seconds / 86400) - 134774;    // days since 1970-01-01
    unsigned secsOfDay = (unsigned)(seconds % 86400);

    // Civil date from a day count (era arithmetic, after Howard Hinnant's
    // public-domain algorithm, reimplemented here).
    s64 z = days + 719468;
    s64 era = (z >= 0 ? z : z - 146096) / 146097;
    unsigned doe = (unsigned)(z - era * 146097);                    // [0, 146096]
    unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    s64 year = (s64)yoe + era * 400;
    unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);         // [0, 365]
    unsigned mp = (5 * doy + 2) / 153;                              // [0, 11]
    unsigned day = doy - (153 * mp + 2) / 5 + 1;                    // [1, 31]
    unsigned month = mp + (mp < 10 ? 3 : -9);                       // [1, 12]
    year += month <= 2;

    snprintf(out, (size_t)size, "%04d-%02u-%02u  %02u:%02u",
             (int)year, month, day, secsOfDay / 3600, (secsOfDay / 60) % 60);
}

void ClockText(char* out, int size)
{
    if (size <= 0) return;
    time_t now = time(NULL);
    struct tm local;
    if (localtime_r(&now, &local))
        snprintf(out, (size_t)size, "%02d:%02d", local.tm_hour, local.tm_min);
    else
        snprintf(out, (size_t)size, "--:--");
}

bool ReadPad(PadState* pad)
{
    pad->connected = false;
    pad->buttons = 0;
    pad->stickY = 0;
    for (unsigned i = 0; i < 4; ++i)
    {
        INPUT_STATE state;
        memset(&state, 0, sizeof(state));
        if (XamInputGetState(i, 0, &state) != ERROR_SUCCESS) continue;
        pad->connected = true;
        pad->buttons |= state.gamepad.buttons;
        if (state.gamepad.left_trigger > 128)  pad->buttons |= BTN_LT;
        if (state.gamepad.right_trigger > 128) pad->buttons |= BTN_RT;
        if (pad->stickY == 0) pad->stickY = state.gamepad.thumb_ly;
    }
    return pad->connected;
}

void ExitToLauncher()
{
    // Returning from the title hands the console back to the dashboard,
    // which DashLaunch turns into its default item (Aurora on this setup) -
    // the same place the XDK build's default-app launch went. xsdk's exit
    // closes the display and the GPU and flushes the log on the way out.
    Log("Exiting to the launcher");
    exit(0);
}

// ------------------------------------------------------------------ v3

bool LaunchTitle(const std::string& path, std::string* error)
{
    // xsdk_launch resolve o caminho (hdd:/usb0:/dvd:/game:), confere que o
    // arquivo existe, liga launch: à pasta do alvo e chama
    // XamLoaderLaunchTitle. Serve para .xex e para o header do container
    // GOD (o mesmo caminho que um dashboard passa ao loader). Só retorna
    // se falhar antes de encerrar este título.
    Log("LaunchTitle: %s", path.c_str());
    if (xsdk_launch(path.c_str(), 0, 0) == 0)
        return true;                   // não deveria voltar
    int e = errno;
    Log("LaunchTitle falhou: errno %d", e);
    if (error)
    {
        if (e == ENOENT) *error = "O arquivo não foi encontrado. Ele pode ter sido movido ou excluído.";
        else if (e == EISDIR) *error = "Isso é uma pasta, não um jogo executável.";
        else
        {
            char b[160];
            snprintf(b, sizeof(b), "O Xbox recusou executar este item (erro %d).", e);
            *error = b;
        }
    }
    return false;
}

std::string LastLaunchPath() { return std::string(); }   // só para teste no PC

namespace
{
bool s_audioOpen = false;
u64  s_audioFrames = 0;
float s_audioLeftover[256 * 2];
int  s_audioLeftoverFrames = 0;
}

bool AudioOpen()
{
    if (s_audioOpen) return true;
    NTSTATUS st = xsdk_audio_open(0);          // 8 frames à frente (43 ms)
    if (!NT_SUCCESS(st))
    {
        Log("xsdk_audio_open falhou: %08X", (unsigned)st);
        s_lastError = (unsigned)st;
        return false;
    }
    s_audioOpen = true;
    s_audioLeftoverFrames = 0;
    return true;
}

bool AudioWrite(const float* stereo, int frames, volatile bool* stop)
{
    if (!s_audioOpen && !AudioOpen()) return false;
    int done = 0;
    while (done < frames || s_audioLeftoverFrames >= 256)
    {
        if (stop && *stop) return false;
        while (s_audioLeftoverFrames < 256 && done < frames)
        {
            s_audioLeftover[s_audioLeftoverFrames * 2] = stereo[done * 2];
            s_audioLeftover[s_audioLeftoverFrames * 2 + 1] = stereo[done * 2 + 1];
            ++s_audioLeftoverFrames;
            ++done;
        }
        if (s_audioLeftoverFrames < 256) break;   // resto fica para a próxima
        float* frame = 0;
        NTSTATUS st;
        do
        {
            if (stop && *stop) return false;
            st = xsdk_audio_next_frame(100, &frame);
        } while (st == STATUS_IO_TIMEOUT);
        if (!NT_SUCCESS(st) || !frame)
        {
            Log("xsdk_audio_next_frame falhou: %08X", (unsigned)st);
            return false;
        }
        // 6 canais, um depois do outro: FL, FR, C, LFE, BL, BR.
        for (int ch = 0; ch < XSDK_AUDIO_CHANNELS; ++ch)
            for (int i = 0; i < XSDK_AUDIO_FRAME_SAMPLES; ++i)
                frame[ch * XSDK_AUDIO_FRAME_SAMPLES + i] =
                    ch == XSDK_AUDIO_FRONT_LEFT  ? s_audioLeftover[i * 2]
                    : ch == XSDK_AUDIO_FRONT_RIGHT ? s_audioLeftover[i * 2 + 1]
                    : 0.0f;
        xsdk_audio_queue_frame();
        s_audioFrames += 256;
        s_audioLeftoverFrames = 0;
    }
    return true;
}

void AudioClose()
{
    if (!s_audioOpen) return;
    s_audioOpen = false;
    s_audioLeftoverFrames = 0;
    xsdk_audio_close();
}

u64 AudioFramesWritten() { return s_audioFrames; }

// Lido pelo laço da interface: com o teclado do sistema aberto, ele
// para de redesenhar a tela inteira atrás do diálogo (era isso que
// deixava o menu da senha e a edição de .txt lentos).
static volatile bool s_keyboardOpen = false;

bool KeyboardOpen() { return s_keyboardOpen; }

static bool PromptTextInner(const char* title, const char* description,
                            const char* initial, std::string& result,
                            bool password)
{
    uint16_t wTitle[128], wDesc[256], wDefault[512], wResult[512];
    ToWide(title, wTitle, 128);
    ToWide(description, wDesc, 256);
    ToWide(initial ? initial : "", wDefault, 512);
    wResult[0] = 0;

    unsigned user = 0;
    char gamertag[XSDK_XAM_GAMERTAG_BYTES];
    unsigned signedIn = 0;
    if (xsdk_xam_signed_in_user(&signedIn, gamertag) == ERROR_SUCCESS)
        user = signedIn;

    // xsdk documents flag 0, the default keyboard. Flag 2 is the value the
    // XAM keyboard is known to take for a masked Latin password entry; it is
    // not named in xsdk's headers, so if XAM refuses it outright the plain
    // keyboard is tried instead, and the log says which happened. Confirm
    // the masking on the console (see PLATAFORMA.md).
    unsigned flags = password ? 2u : 0u;
    for (int attempt = 0; attempt < 12; ++attempt)
    {
        XAM_OVERLAPPED overlapped;
        xsdk_xam_prepare(&overlapped);
        unsigned returned = xsdk_xam_returned(&overlapped,
            XamShowKeyboardUI(user, flags, wDefault, wTitle, wDesc,
                              wResult, 512, &overlapped));
        if (returned == ERROR_IO_PENDING)
        {
            // Blocking is safe here: this runs on the worker thread while
            // the UI thread keeps presenting, which XAM's dialog needs.
            // The wait is on the overlapped event, so it returns the
            // moment the keyboard closes; the timeout only paces how
            // often this thread wakes to re-check, and 1 s is plenty.
            unsigned done;
            do { done = xsdk_xam_wait(&overlapped, 1000, NULL); }
            while (done == ERROR_IO_INCOMPLETE);
            if (done != ERROR_SUCCESS)
            {
                Log("Keyboard closed without text (result %u, extended %u)",
                    done, overlapped.extended_error);
                return false;          // cancelled
            }
            FromWide(wResult, 512, result);
            return true;
        }
        if (returned == ERROR_SUCCESS)
        {
            FromWide(wResult, 512, result);
            return true;
        }
        Log("XamShowKeyboardUI(flags %u) refused: %u", flags, returned);
        if (flags != 0)
        {
            flags = 0;                 // password flag refused: plain keyboard
            continue;
        }
        // XAM also refuses a dialog under the Guide or straight after
        // another one; give it a moment and ask again.
        SleepMs(300);
    }
    return false;
}

static bool PromptTextImpl(const char* title, const char* description,
                           const char* initial, std::string& result,
                           bool password)
{
    s_keyboardOpen = true;
    bool ok = PromptTextInner(title, description, initial, result, password);
    s_keyboardOpen = false;
    return ok;
}

bool PromptText(const char* title, const char* description,
                std::string& result, bool password)
{
    return PromptTextImpl(title, description, "", result, password);
}

bool PromptTextWithDefault(const char* title, const char* description,
                           const std::string& initial, std::string& result)
{
    return PromptTextImpl(title, description, initial.c_str(), result, false);
}

// ------------------------------------------------------------------ threads

void* ThreadStart(ThreadFn fn, void* arg)
{
    HANDLE thread = 0;
    // 1 MB of stack, on hardware thread 4 (core 2): the UI thread keeps
    // core 0 to itself, as the XDK build arranged with XSetThreadProcessor.
    NTSTATUS st = xsdk_thread_create_on(&thread, 1024 * 1024,
                                        (XsdkThreadEntry)fn, arg, 4);
    if (!NT_SUCCESS(st))
    {
        Log("xsdk_thread_create_on failed: %08X, trying the caller's thread",
            (unsigned)st);
        st = xsdk_thread_create(&thread, 1024 * 1024, (XsdkThreadEntry)fn, arg);
        if (!NT_SUCCESS(st))
        {
            Log("xsdk_thread_create failed: %08X", (unsigned)st);
            return 0;
        }
    }
    return (void*)(uintptr_t)thread;
}

void ThreadJoin(void* t)
{
    if (!t) return;
    HANDLE thread = (HANDLE)(uintptr_t)t;
    NtWaitForSingleObjectEx(thread, USER_MODE, 0, NULL);
    NtClose(thread);
}

void* MutexCreate()
{
    // Recursive, like the CRITICAL_SECTION the XDK build used.
    pthread_mutex_t* mutex = new pthread_mutex_t;
    pthread_mutexattr_t attr;
    pthread_mutexattr_init(&attr);
    pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_RECURSIVE);
    pthread_mutex_init(mutex, &attr);
    pthread_mutexattr_destroy(&attr);
    return mutex;
}

void MutexLock(void* m)   { pthread_mutex_lock((pthread_mutex_t*)m); }
void MutexUnlock(void* m) { pthread_mutex_unlock((pthread_mutex_t*)m); }

void MutexFree(void* m)
{
    pthread_mutex_destroy((pthread_mutex_t*)m);
    delete (pthread_mutex_t*)m;
}

} // namespace Plat

// newlib's clock() is built on times(), which xsdk does not provide; the
// UnRAR library calls clock(). CLOCKS_PER_SEC is 1000 here, so monotonic
// milliseconds are the tick count. There is no user/system split to report.
extern "C" clock_t times(struct tms* buffer)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    clock_t ticks = (clock_t)((unsigned long long)ts.tv_sec * 1000 +
                              (unsigned)ts.tv_nsec / 1000000);
    if (buffer)
    {
        buffer->tms_utime = ticks;
        buffer->tms_stime = 0;
        buffer->tms_cutime = 0;
        buffer->tms_cstime = 0;
    }
    return ticks;
}
