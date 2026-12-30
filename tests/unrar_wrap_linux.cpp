// unrar_wrap_linux.cpp - nos testes do PC, o UnRAR usa a libc de verdade.
// Este arquivo é o equivalente Linux do dispatch que o xbox_posix.cpp faz
// no Xbox: open/read/lseek/fstat/stat/lstat/access/close são interceptados
// com -Wl,--wrap (ver run_tests.sh) e, quando o nome é o arquivo virtual
// registrado pelo Fmt_Rar (RAR dividido bruto ".rar.001"), servem as partes
// concatenadas via SplitSource. Todo o resto passa direto para a libc.
#include "Split.h"
#include <errno.h>
#include <fcntl.h>
#include <map>
#include <stdarg.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

extern "C"
{
int __real_open(const char* path, int flags, ...);
int __real___open_2(const char* path, int flags);
ssize_t __real_read(int fd, void* buf, size_t n);
ssize_t __real_write(int fd, const void* buf, size_t n);
off_t __real_lseek(int fd, off_t off, int whence);
int __real_close(int fd);
int __real_fstat(int fd, struct stat* st);
int __real_stat(const char* path, struct stat* st);
int __real_lstat(const char* path, struct stat* st);
int __real_access(const char* path, int mode);
}

namespace
{
std::map<int, SplitSource*> s_fds;   // fd real (/dev/null) -> fonte dividida

SplitSource* FindFd(int fd)
{
    std::map<int, SplitSource*>::iterator it = s_fds.find(fd);
    return it == s_fds.end() ? 0 : it->second;
}

int OpenVirtual(const char* path)
{
    SplitSource* split = Split_OpenVirtual(path);
    if (!split) return -2;                       // não é virtual
    int fd = __real_open("/dev/null", O_RDONLY);
    if (fd < 0) { Split_Close(split); return -1; }
    s_fds[fd] = split;
    return fd;
}

bool VirtualStat(const char* path, struct stat* st)
{
    s64 size = Split_VirtualSize(path);
    if (size < 0) return false;
    memset(st, 0, sizeof(*st));
    st->st_mode = S_IFREG | 0444;
    st->st_size = (off_t)size;
    st->st_nlink = 1;
    return true;
}
} // namespace

extern "C"
{

int __wrap_open(const char* path, int flags, ...)
{
    mode_t mode = 0;
    if (flags & O_CREAT)
    {
        va_list ap;
        va_start(ap, flags);
        mode = va_arg(ap, mode_t);
        va_end(ap);
    }
    if ((flags & O_ACCMODE) == O_RDONLY && !(flags & (O_CREAT | O_TRUNC)))
    {
        int fd = OpenVirtual(path);
        if (fd != -2) return fd;
    }
    return __real_open(path, flags, mode);
}

int __wrap___open_2(const char* path, int flags)
{
    if ((flags & O_ACCMODE) == O_RDONLY && !(flags & (O_CREAT | O_TRUNC)))
    {
        int fd = OpenVirtual(path);
        if (fd != -2) return fd;
    }
    return __real___open_2(path, flags);
}

ssize_t __wrap_read(int fd, void* buf, size_t n)
{
    SplitSource* split = FindFd(fd);
    if (!split) return __real_read(fd, buf, n);
    int r = Split_Read(split, buf, (unsigned)n);
    if (r < 0) { errno = EIO; return -1; }
    return r;
}

ssize_t __wrap_write(int fd, const void* buf, size_t n)
{
    if (FindFd(fd)) { errno = EACCES; return -1; }   // dividido é só leitura
    return __real_write(fd, buf, n);
}

off_t __wrap_lseek(int fd, off_t off, int whence)
{
    SplitSource* split = FindFd(fd);
    if (!split) return __real_lseek(fd, off, whence);
    if (!Split_Seek(split, off, whence)) { errno = EINVAL; return -1; }
    return (off_t)Split_Tell(split);
}

int __wrap_close(int fd)
{
    std::map<int, SplitSource*>::iterator it = s_fds.find(fd);
    if (it != s_fds.end())
    {
        Split_Close(it->second);
        s_fds.erase(it);
    }
    return __real_close(fd);
}

int __wrap_fstat(int fd, struct stat* st)
{
    SplitSource* split = FindFd(fd);
    if (!split) return __real_fstat(fd, st);
    memset(st, 0, sizeof(*st));
    st->st_mode = S_IFREG | 0444;
    st->st_size = (off_t)Split_Size(split);
    st->st_nlink = 1;
    return 0;
}

int __wrap_stat(const char* path, struct stat* st)
{
    if (VirtualStat(path, st)) return 0;
    return __real_stat(path, st);
}

int __wrap_lstat(const char* path, struct stat* st)
{
    if (VirtualStat(path, st)) return 0;
    return __real_lstat(path, st);
}

int __wrap_access(const char* path, int mode)
{
    if (Split_VirtualSize(path) >= 0)
    {
        if (mode & W_OK) { errno = EACCES; return -1; }
        return 0;
    }
    return __real_access(path, mode);
}

} // extern "C"
