// xbox_posix.cpp - POSIX subset for UnRAR on Xbox 360, on the kernel's Nt*
// file calls through the open xsdk toolchain (no XDK, no Win32).
// Compiled into the unrar_xbox library only.
//
// Part of the Se7enZip port of UnRAR. UnRAR source code may not be used to
// develop a RAR (WinRAR) compatible archiver.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <time.h>

#include "xsdk/kernel.h"

// Declarations only - the renaming macros are skipped for the implementation.
#define XP_IMPLEMENTATION
#include "xbox_posix.h"

// v4: arquivo dividido bruto ("jogo.rar.001"/".002"...) registrado como
// virtual pelo Fmt_Rar; abrir/statar esse nome serve as partes concatenadas.
#include "Split.h"

namespace
{

// FILE_SHARE_DELETE is NT's value; xsdk/kernel.h names only read/write.
const unsigned kShareAll = FILE_SHARE_READ | FILE_SHARE_WRITE | 0x00000004;

struct DriveMap
{
    const char* name;
    const char* device;
};

// Same drive names as src/xbox/Platform_Xbox.cpp; keep the two in step.
const DriveMap kDrives[] = {
    { "Hdd",  "\\Device\\Harddisk0\\Partition1" },
    { "Usb0", "\\Device\\Mass0" },
    { "Usb1", "\\Device\\Mass1" },
    { "Usb2", "\\Device\\Mass2" },
    { "Dvd",  "\\Device\\Cdrom0" },
};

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

// "Usb0:/dir/a.rar" or "/Usb0:/dir" -> kernel path + OBJECT_ATTRIBUTES root.
// Known drives become device paths; other "Name:\..." paths go to the
// kernel's DOS devices; relative paths are taken from game:\.
void KernelPath(const char* in, char* out, size_t size, HANDLE& root)
{
    while (in[0] == '/' || in[0] == '\\')
    {
        const char* colon = strchr(in, ':');
        const char* slash = strpbrk(in + 1, "/\\");
        if (colon && (!slash || colon < slash)) ++in;  // strip '/' before "Dev:"
        else break;
    }
    char p[1024];
    size_t i = 0;
    for (; in[i] && i + 1 < sizeof(p); ++i)
        p[i] = (in[i] == '/') ? '\\' : in[i];
    p[i] = 0;
    if (i > 0 && p[i - 1] == ':' && i + 1 < sizeof(p)) { p[i] = '\\'; p[i + 1] = 0; }

    const char* colon = strchr(p, ':');
    const char* slash = strchr(p, '\\');
    root = 0;
    if (colon && (!slash || colon < slash))
    {
        size_t driveLen = (size_t)(colon - p);
        const char* rest = colon + 1;
        while (*rest == '\\') ++rest;
        for (size_t d = 0; d < sizeof(kDrives) / sizeof(kDrives[0]); ++d)
        {
            if (driveLen == strlen(kDrives[d].name) &&
                EqualNoCase(p, kDrives[d].name, driveLen))
            {
                snprintf(out, size, "%s\\%s", kDrives[d].device, rest);
                return;
            }
        }
        snprintf(out, size, "%s", p);  // "game:\...", "Hdd1:\...", as written
        root = OB_DOS_DEVICES;
        return;
    }
    if (p[0] == '\\')
    {
        snprintf(out, size, "%s", p);
        return;
    }
    snprintf(out, size, "game:\\%s", p);
    root = OB_DOS_DEVICES;
}

NTSTATUS OpenKernel(const char* path, unsigned access, unsigned disposition,
                    unsigned options, unsigned share, HANDLE* handle)
{
    char kernel[1024];
    HANDLE root = 0;
    KernelPath(path, kernel, sizeof(kernel), root);
    ANSI_STRING name;
    name.length = (uint16_t)strlen(kernel);
    name.maximum_length = (uint16_t)(strlen(kernel) + 1);
    name.pointer = kernel;
    OBJECT_ATTRIBUTES attributes;
    attributes.root_directory = root;
    attributes.name = &name;
    attributes.attributes = 0;
    IO_STATUS_BLOCK io;
    return NtCreateFile(handle, access | SYNCHRONIZE, &attributes, &io, NULL,
                        FILE_ATTRIBUTE_NORMAL, share, disposition,
                        options | FILE_SYNCHRONOUS_IO_NONALERT);
}

int ErrnoFromStatus(NTSTATUS st)
{
    switch (st)
    {
    case STATUS_OBJECT_NAME_NOT_FOUND:
    case STATUS_OBJECT_PATH_NOT_FOUND:
    case STATUS_NO_SUCH_FILE:
    case STATUS_DEVICE_REMOVED:
    case STATUS_NO_SUCH_DEVICE:
        return ENOENT;
    case STATUS_OBJECT_NAME_COLLISION:
        return EEXIST;
    case STATUS_ACCESS_DENIED:
    case STATUS_SHARING_VIOLATION:
        return EACCES;
    case STATUS_DIRECTORY_NOT_EMPTY:
        return ENOTEMPTY;
    case STATUS_DISK_FULL:
        return ENOSPC;
    case STATUS_FILE_IS_A_DIRECTORY:
        return EISDIR;
    case STATUS_NOT_A_DIRECTORY:
        return ENOTDIR;
    default:
        return EIO;
    }
}

time_t FileTimeToUnix(uint64_t t)
{
    if (t < 116444736000000000ULL) return 0;
    return (time_t)((t - 116444736000000000ULL) / 10000000ULL);
}

void FillStat(const FILE_NETWORK_OPEN_INFORMATION& info, struct xp_stat* st)
{
    memset(st, 0, sizeof(*st));
    bool isDir = (info.attributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
    st->st_mode = isDir ? (S_IFDIR | 0777) : (S_IFREG | 0666);
    st->st_size = (long long)info.end_of_file;
    st->st_mtime = FileTimeToUnix(info.last_write_time);
    st->st_atime = FileTimeToUnix(info.last_access_time);
    st->st_ctime = FileTimeToUnix(info.creation_time);
    st->st_nlink = 1;
}

// ---------------------------------------------------------------- fd table

const int kMaxFd = 64;
struct FdSlot { HANDLE h; long long pos; bool used; SplitSource* split; };
FdSlot s_fd[kMaxFd];

FdSlot* FdFind(int fd)
{
    if (fd < 3 || fd >= kMaxFd || !s_fd[fd].used) { errno = EBADF; return NULL; }
    return &s_fd[fd];
}

long long FdSize(FdSlot* f)
{
    if (f->split) return (long long)Split_Size(f->split);
    FILE_NETWORK_OPEN_INFORMATION info;
    IO_STATUS_BLOCK io;
    NTSTATUS st = NtQueryInformationFile(f->h, &io, &info, sizeof(info),
                                         FILE_NETWORK_OPEN_INFORMATION_CLASS);
    return NT_SUCCESS(st) ? (long long)info.end_of_file : -1;
}

bool DeleteCommon(const char* path, unsigned options)
{
    HANDLE h = 0;
    NTSTATUS st = OpenKernel(path, DELETE, FILE_OPEN, options, kShareAll, &h);
    if (!NT_SUCCESS(st)) { errno = ErrnoFromStatus(st); return false; }
    FILE_DISPOSITION_INFORMATION disposition;
    disposition.delete_file = 1;
    IO_STATUS_BLOCK io;
    st = NtSetInformationFile(h, &io, &disposition, sizeof(disposition),
                              FILE_DISPOSITION_INFORMATION_CLASS);
    NTSTATUS closeSt = NtClose(h);
    if (!NT_SUCCESS(st)) { errno = ErrnoFromStatus(st); return false; }
    if (!NT_SUCCESS(closeSt)) { errno = ErrnoFromStatus(closeSt); return false; }
    return true;
}

} // namespace

extern "C" {

int xp_open(const char* path, int flags, ...)
{
    // arquivo virtual dividido (só leitura): as partes concatenadas
    if ((flags & 3) == O_RDONLY && !(flags & (O_CREAT | O_TRUNC)))
    {
        SplitSource* split = Split_OpenVirtual(path);
        if (split)
        {
            for (int fd = 3; fd < kMaxFd; ++fd)
                if (!s_fd[fd].used)
                {
                    s_fd[fd].used = true;
                    s_fd[fd].h = 0;
                    s_fd[fd].pos = 0;
                    s_fd[fd].split = split;
                    return fd;
                }
            Split_Close(split);
            errno = EMFILE;
            return -1;
        }
    }
    unsigned access = GENERIC_READ;
    if ((flags & 3) == O_WRONLY) access = GENERIC_WRITE;
    if ((flags & 3) == O_RDWR)   access = GENERIC_READ | GENERIC_WRITE;
    unsigned disp = FILE_OPEN;
    if ((flags & O_CREAT) && (flags & O_EXCL))       disp = FILE_CREATE;
    else if ((flags & O_CREAT) && (flags & O_TRUNC)) disp = FILE_OVERWRITE_IF;
    else if (flags & O_CREAT)                        disp = FILE_OPEN_IF;
    else if (flags & O_TRUNC)                        disp = FILE_OVERWRITE;

    HANDLE h = 0;
    NTSTATUS st = OpenKernel(path, access, disp, FILE_NON_DIRECTORY_FILE,
                             kShareAll, &h);
    if (!NT_SUCCESS(st)) { errno = ErrnoFromStatus(st); return -1; }
    for (int fd = 3; fd < kMaxFd; ++fd)
        if (!s_fd[fd].used)
        {
            s_fd[fd].used = true;
            s_fd[fd].h = h;
            s_fd[fd].pos = 0;
            s_fd[fd].split = 0;
            return fd;
        }
    NtClose(h);
    errno = EMFILE;
    return -1;
}

int xp_close(int fd)
{
    FdSlot* f = FdFind(fd);
    if (!f) return -1;
    if (f->split)
    {
        Split_Close(f->split);
        f->split = 0;
        f->used = false;
        return 0;
    }
    NTSTATUS st = NtClose(f->h);
    f->used = false;
    if (!NT_SUCCESS(st)) { errno = ErrnoFromStatus(st); return -1; }
    return 0;
}

xp_ssize_t xp_read(int fd, void* buf, size_t n)
{
    FdSlot* f = FdFind(fd);
    if (!f) return -1;
    if (f->split)
    {
        int r = Split_Read(f->split, buf, (unsigned)n);
        if (r < 0) { errno = EIO; return -1; }
        f->pos = (long long)Split_Tell(f->split);
        return (xp_ssize_t)r;
    }
    uint64_t offset = (uint64_t)f->pos;
    IO_STATUS_BLOCK io;
    NTSTATUS st = NtReadFile(f->h, 0, NULL, NULL, &io, buf, (uint32_t)n, &offset);
    if (st == STATUS_END_OF_FILE) return 0;
    if (!NT_SUCCESS(st)) { errno = ErrnoFromStatus(st); return -1; }
    f->pos += io.information;
    return (xp_ssize_t)io.information;
}

xp_ssize_t xp_write(int fd, const void* buf, size_t n)
{
    FdSlot* f = FdFind(fd);
    if (!f) return -1;
    if (f->split) { errno = EACCES; return -1; }   // dividido é só leitura
    uint64_t offset = (uint64_t)f->pos;
    IO_STATUS_BLOCK io;
    NTSTATUS st = NtWriteFile(f->h, 0, NULL, NULL, &io, buf, (uint32_t)n, &offset);
    if (!NT_SUCCESS(st)) { errno = ErrnoFromStatus(st); return -1; }
    f->pos += io.information;
    return (xp_ssize_t)io.information;
}

xp_off_t xp_lseek(int fd, xp_off_t off, int whence)
{
    FdSlot* f = FdFind(fd);
    if (!f) return -1;
    long long target = off;
    if (whence == SEEK_CUR) target = f->pos + off;
    else if (whence == SEEK_END)
    {
        long long size = FdSize(f);
        if (size < 0) { errno = EIO; return -1; }
        target = size + off;
    }
    if (target < 0) { errno = EINVAL; return -1; }
    if (f->split && !Split_Seek(f->split, target, 0)) { errno = EINVAL; return -1; }
    f->pos = target;
    return (xp_off_t)target;
}

int xp_ftruncate(int fd, xp_off_t len)
{
    FdSlot* f = FdFind(fd);
    if (!f) return -1;
    if (f->split) { errno = EACCES; return -1; }
    long long oldSize = FdSize(f);
    FILE_END_OF_FILE_INFORMATION end;
    end.end_of_file = (uint64_t)len;
    IO_STATUS_BLOCK io;
    NTSTATUS st = NtSetInformationFile(f->h, &io, &end, sizeof(end),
                                       FILE_END_OF_FILE_INFORMATION_CLASS);
    if (!NT_SUCCESS(st)) { errno = ErrnoFromStatus(st); return -1; }
    // A file grown again would read back its old bytes, not zeros, so the
    // grown part is written out as zeros (as xsdk's ftruncate does).
    if (oldSize >= 0 && len > oldSize)
    {
        static const char zeros[8192] = { 0 };
        long long at = oldSize;
        while (at < len)
        {
            unsigned chunk = (unsigned)((len - at) < (long long)sizeof(zeros)
                                            ? (len - at) : (long long)sizeof(zeros));
            uint64_t offset = (uint64_t)at;
            st = NtWriteFile(f->h, 0, NULL, NULL, &io, zeros, chunk, &offset);
            if (!NT_SUCCESS(st)) { errno = ErrnoFromStatus(st); return -1; }
            at += chunk;
        }
    }
    return 0;
}

int xp_fsync(int fd)
{
    FdSlot* f = FdFind(fd);
    if (!f) return -1;
    if (f->split) return 0;
    IO_STATUS_BLOCK io;
    NTSTATUS st = NtFlushBuffersFile(f->h, &io);
    if (!NT_SUCCESS(st)) { errno = ErrnoFromStatus(st); return -1; }
    return 0;
}

int xp_fstat(int fd, struct xp_stat* st)
{
    FdSlot* f = FdFind(fd);
    if (!f) return -1;
    if (f->split)
    {
        memset(st, 0, sizeof(*st));
        st->st_mode = S_IFREG | 0444;
        st->st_size = (long long)Split_Size(f->split);
        st->st_nlink = 1;
        return 0;
    }
    FILE_NETWORK_OPEN_INFORMATION info;
    IO_STATUS_BLOCK io;
    NTSTATUS status = NtQueryInformationFile(f->h, &io, &info, sizeof(info),
                                             FILE_NETWORK_OPEN_INFORMATION_CLASS);
    if (!NT_SUCCESS(status)) { errno = ErrnoFromStatus(status); return -1; }
    FillStat(info, st);
    return 0;
}

int xp_stat_(const char* path, struct xp_stat* st)
{
    long long virtualSize = (long long)Split_VirtualSize(path);
    if (virtualSize >= 0)
    {
        memset(st, 0, sizeof(*st));
        st->st_mode = S_IFREG | 0444;
        st->st_size = virtualSize;
        st->st_nlink = 1;
        return 0;
    }
    char kernel[1024];
    HANDLE root = 0;
    KernelPath(path, kernel, sizeof(kernel), root);
    ANSI_STRING name;
    name.length = (uint16_t)strlen(kernel);
    name.maximum_length = (uint16_t)(strlen(kernel) + 1);
    name.pointer = kernel;
    OBJECT_ATTRIBUTES attributes;
    attributes.root_directory = root;
    attributes.name = &name;
    attributes.attributes = 0;
    FILE_NETWORK_OPEN_INFORMATION info;
    NTSTATUS status = NtQueryFullAttributesFile(&attributes, &info);
    if (!NT_SUCCESS(status)) { errno = ErrnoFromStatus(status); return -1; }
    FillStat(info, st);
    return 0;
}

int xp_mkdir(const char* path, xp_mode_t)
{
    HANDLE h = 0;
    NTSTATUS st = OpenKernel(path, GENERIC_READ, FILE_CREATE, FILE_DIRECTORY_FILE,
                             FILE_SHARE_READ | FILE_SHARE_WRITE, &h);
    if (!NT_SUCCESS(st)) { errno = ErrnoFromStatus(st); return -1; }
    NtClose(h);
    return 0;
}

int xp_rmdir(const char* path)
{
    return DeleteCommon(path, FILE_DIRECTORY_FILE) ? 0 : -1;
}

int xp_remove(const char* path)
{
    return DeleteCommon(path, FILE_NON_DIRECTORY_FILE) ? 0 : -1;
}

int xp_rename(const char* from, const char* to)
{
    HANDLE h = 0;
    NTSTATUS st = OpenKernel(from, DELETE, FILE_OPEN, 0, kShareAll, &h);
    if (!NT_SUCCESS(st)) { errno = ErrnoFromStatus(st); return -1; }
    char kernelTo[1024];
    HANDLE root = 0;
    KernelPath(to, kernelTo, sizeof(kernelTo), root);
    FILE_RENAME_INFORMATION rename;
    memset(&rename, 0, sizeof(rename));
    // MoveFileA, which this replaces, refused to overwrite; keep that.
    rename.replace_if_exists = 0;
    rename.root_directory = 0;
    rename.name.length = (uint16_t)strlen(kernelTo);
    rename.name.maximum_length = (uint16_t)(strlen(kernelTo) + 1);
    rename.name.pointer = kernelTo;
    IO_STATUS_BLOCK io;
    st = NtSetInformationFile(h, &io, &rename, sizeof(rename),
                              FILE_RENAME_INFORMATION_CLASS);
    NTSTATUS closeSt = NtClose(h);
    if (!NT_SUCCESS(st)) { errno = ErrnoFromStatus(st); return -1; }
    if (!NT_SUCCESS(closeSt)) { errno = ErrnoFromStatus(closeSt); return -1; }
    return 0;
}

int xp_access(const char* path, int)
{
    struct xp_stat st;
    return xp_stat_(path, &st);
}

int       xp_chmod(const char*, xp_mode_t) { return 0; }
xp_mode_t xp_umask(xp_mode_t) { return 022; }
int       xp_utime(const char*, const struct xp_utimbuf*) { return 0; }  // keep extraction time

int xp_statvfs_(const char* path, struct xp_statvfs* s)
{
    // The volume of whatever drive the path is on: open the path itself
    // (a folder or file of the volume) and ask for its size information.
    HANDLE h = 0;
    NTSTATUS st = OpenKernel(path, GENERIC_READ, FILE_OPEN, 0,
                             FILE_SHARE_READ | FILE_SHARE_WRITE, &h);
    if (!NT_SUCCESS(st))
    {
        // The path may not exist yet; its drive root does.
        char rootPath[64];
        const char* colon = strchr(path, ':');
        if (!colon) { errno = ErrnoFromStatus(st); return -1; }
        size_t n = (size_t)(colon - path) + 1;
        if (n + 2 > sizeof(rootPath)) { errno = ENOENT; return -1; }
        memcpy(rootPath, path, n);
        rootPath[n] = '\\';
        rootPath[n + 1] = 0;
        st = OpenKernel(rootPath, GENERIC_READ, FILE_OPEN, FILE_DIRECTORY_FILE,
                        FILE_SHARE_READ | FILE_SHARE_WRITE, &h);
        if (!NT_SUCCESS(st)) { errno = ErrnoFromStatus(st); return -1; }
    }
    FILE_FS_SIZE_INFORMATION size;
    IO_STATUS_BLOCK io;
    st = NtQueryVolumeInformationFile(h, &io, &size, sizeof(size),
                                      FILE_FS_SIZE_INFORMATION_CLASS);
    NtClose(h);
    memset(s, 0, sizeof(*s));
    if (!NT_SUCCESS(st)) { errno = ErrnoFromStatus(st); return -1; }
    unsigned long long unit =
        (unsigned long long)size.sectors_per_allocation_unit * size.bytes_per_sector;
    s->f_bsize = s->f_frsize = 1;
    s->f_bavail = size.available_allocation_units * unit;
    s->f_bfree = size.available_allocation_units * unit;
    s->f_blocks = size.total_allocation_units * unit;
    return 0;
}

char* xp_getcwd(char* buf, size_t size)
{
    if (!buf || size < 2) return NULL;
    strcpy(buf, "/");                  // paths we pass are absolute
    return buf;
}

struct xp_DIR
{
    HANDLE h;
    bool   restart;
    bool   done;
    unsigned nextOffset;
    unsigned validBytes;
    char   buffer[8192];
    struct xp_dirent ent;
};

xp_DIR* xp_opendir(const char* path)
{
    HANDLE h = 0;
    NTSTATUS st = OpenKernel(path, GENERIC_READ, FILE_OPEN, FILE_DIRECTORY_FILE,
                             FILE_SHARE_READ | FILE_SHARE_WRITE, &h);
    if (!NT_SUCCESS(st)) { errno = ErrnoFromStatus(st); return NULL; }
    xp_DIR* d = (xp_DIR*)malloc(sizeof(xp_DIR));
    if (!d) { NtClose(h); errno = ENOMEM; return NULL; }
    d->h = h;
    d->restart = true;
    d->done = false;
    d->nextOffset = 0;
    d->validBytes = 0;
    return d;
}

struct xp_dirent* xp_readdir(xp_DIR* d)
{
    for (;;)
    {
        if (d->nextOffset + sizeof(FILE_DIRECTORY_INFORMATION) > d->validBytes)
        {
            if (d->done) return NULL;
            // Zeroed every round: a FAT32 stick's driver leaves
            // next_entry_offset unwritten (as xsdk's readdir notes).
            memset(d->buffer, 0, sizeof(d->buffer));
            static const ANSI_STRING all = { 1, 2, "*" };
            IO_STATUS_BLOCK io;
            NTSTATUS st = NtQueryDirectoryFile(
                d->h, 0, NULL, NULL, &io,
                (FILE_DIRECTORY_INFORMATION*)d->buffer, sizeof(d->buffer),
                d->restart ? &all : NULL, d->restart ? 1 : 0);
            d->restart = false;
            if (st == STATUS_NO_MORE_FILES || st == STATUS_NO_SUCH_FILE)
            {
                d->done = true;
                return NULL;
            }
            if (!NT_SUCCESS(st) && st != STATUS_BUFFER_OVERFLOW)
            {
                errno = ErrnoFromStatus(st);
                d->done = true;
                return NULL;
            }
            d->validBytes = sizeof(d->buffer);
            d->nextOffset = 0;
            if (st == STATUS_BUFFER_OVERFLOW && io.information == 0)
            {
                d->done = true;
                return NULL;
            }
        }
        const FILE_DIRECTORY_INFORMATION* e =
            (const FILE_DIRECTORY_INFORMATION*)(d->buffer + d->nextOffset);
        unsigned nameAt = d->nextOffset + (unsigned)sizeof(FILE_DIRECTORY_INFORMATION);
        unsigned nameBytes = e->file_name_length;
        if (nameAt + nameBytes > sizeof(d->buffer))
        {
            d->done = true;
            return NULL;
        }
        d->nextOffset = e->next_entry_offset
                            ? d->nextOffset + e->next_entry_offset
                            : (unsigned)sizeof(d->buffer);
        if (nameBytes == 0) continue;
        if (nameBytes >= sizeof(d->ent.d_name)) nameBytes = sizeof(d->ent.d_name) - 1;
        memcpy(d->ent.d_name, e->file_name, nameBytes);
        d->ent.d_name[nameBytes] = 0;
        if (!strcmp(d->ent.d_name, ".") || !strcmp(d->ent.d_name, ".."))
            continue;
        return &d->ent;
    }
}

int xp_closedir(xp_DIR* d)
{
    if (!d) return -1;
    NtClose(d->h);
    free(d);
    return 0;
}

int   xp_isatty(int) { return 0; }
int   xp_fileno(FILE*) { return 0; }
int   xp_getpid(void) { return 0x5E7E; }  // must stay constant: UnRAR derives its in-memory password key from it
char* xp_getenv(const char*) { return NULL; }
char* xp_getpass(const char*) { static char empty[1] = { 0 }; return empty; }
char* xp_setlocale(int, const char*) { static char c[] = "C"; return c; }
xp_sighandler_t xp_signal(int, xp_sighandler_t) { return 0; }
int   xp_dup(int) { errno = EBADF; return -1; }
int   xp_link(const char*, const char*) { errno = EACCES; return -1; }  // no hard links on FATX
struct passwd* xp_getpwnam(const char*) { return NULL; }
struct group*  xp_getgrnam(const char*) { return NULL; }
int   xp_chown(const char*, unsigned int, unsigned int) { return 0; }

} // extern "C"
