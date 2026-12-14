/* Directory-relative Solaris 7 operations through procfs. */

/* Export the native ABI under standard names and large-file APIs under
 * explicit 64-bit names. Rebuild affected consumers with matching headers. */
#ifdef _FILE_OFFSET_BITS
#undef _FILE_OFFSET_BITS
#endif
#define _FILE_OFFSET_BITS 32
#define _LARGEFILE_SOURCE 1
#define _LARGEFILE64_SOURCE 1

#include <sys/types.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include <dirent.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <limits.h>

#ifndef AT_SYMLINK_NOFOLLOW
#define AT_SYMLINK_NOFOLLOW 0x100
#endif
#ifndef AT_REMOVEDIR
#define AT_REMOVEDIR 0x200
#endif

#ifndef AT_EACCESS
#define AT_EACCESS 0x10
#endif

#include "at_path.h"
#include <sys/ioctl.h>
#include "../sstvfs/sstvfs.h"

static int
sst_control(void)
{
    int fd = open("/devices/pseudo/sstvfs@0:ctl", O_RDONLY);
    if (fd < 0) { if (errno == ENOENT) errno = ENOTSUP; return -1; }
    if (ioctl(fd, SSTVFS_ABI, 0) != 2) {
        close(fd); errno = ENOTSUP; return -1;
    }
    return fd;
}

static int
sst_openat(int dirfd, const char *name, int flags, mode_t mode, int large)
{
    char buf[PATH_MAX];
    int ctl, fd, saved, cmd = SSTVFS_OPEN;
    if (flags & ~(SSTVFS_NOFOLLOW | O_DIRECTORY | O_CLOEXEC | O_CREAT |
                  O_TRUNC | O_EXCL | O_LARGEFILE | O_NONBLOCK | O_NOCTTY |
                  O_ACCMODE | O_APPEND)) { errno = ENOTSUP; return -1; }
    if ((flags & O_DIRECTORY) && (flags & (O_CREAT|O_TRUNC|O_ACCMODE))) {
        errno = EINVAL; return -1;
    }
    if ((flags & O_ACCMODE) == O_WRONLY) cmd |= SSTVFS_WRITE;
    else if ((flags & O_ACCMODE) == O_RDWR) cmd |= SSTVFS_RDWR;
    else if ((flags & O_ACCMODE) != O_RDONLY || (flags & O_TRUNC)) {
        errno = EINVAL; return -1;
    }
    if (flags & O_APPEND) cmd |= SSTVFS_APPEND;
    if (flags & O_NONBLOCK) cmd |= SSTVFS_NONBLOCK;
    if (large || (flags & O_LARGEFILE)) cmd |= SSTVFS_LARGE;
    if (flags & O_DIRECTORY) cmd |= SSTVFS_DIRECTORY;
    name = at_path(dirfd, name, buf);
    if (!name) return -1;
    ctl = sst_control();
    if (ctl < 0) return -1;
    fd = -1;
    if (flags & O_CREAT) {
        /* An exclusive create never opens a preexisting entry. If another
         * entry exists, the only retry is the checked kernel open. */
        int create = (flags | O_EXCL) & ~(SSTVFS_NOFOLLOW|O_CLOEXEC|O_TRUNC);
        fd = large ? open64(name, create, mode) : open(name, create, mode);
        if (fd >= 0 || (flags & O_EXCL) || errno != EEXIST) goto done;
    }
    fd = ioctl(ctl, cmd, name);
    if (fd >= 0 && (flags & O_TRUNC) && ftruncate(fd, 0)) {
        saved = errno; close(fd); errno = saved; fd = -1;
    }
done:
    saved = errno;
    close(ctl);
    if (fd < 0) { errno = saved; return -1; }
    if ((flags & O_CLOEXEC) && fcntl(fd, F_SETFD, FD_CLOEXEC) < 0) {
        saved = errno; close(fd); errno = saved; return -1;
    }
    return fd;
}

static int
openat_common(int dirfd, const char *pathname, int flags, mode_t mode, int large)
{
    char path[PATH_MAX];
    int result, error, kernel_flags;
    if (flags & SSTVFS_NOFOLLOW) { errno = ENOTSUP; return -1; }
    /* Do not truncate/create a file while emulating a directory check.
     * The read-only form uses NONBLOCK so a FIFO cannot hang before fstat. */
    if ((flags & O_DIRECTORY) && ((flags & O_ACCMODE) != O_RDONLY ||
        (flags & (O_CREAT|O_TRUNC)))) { errno = ENOTSUP; return -1; }
    kernel_flags = flags & ~(O_CLOEXEC|O_DIRECTORY);
    if (flags & O_DIRECTORY) kernel_flags |= O_NONBLOCK;
    pathname = at_path(dirfd, pathname, path);
    if (!pathname) return -1;
    result = large ? open64(pathname, kernel_flags, mode) : open(pathname, kernel_flags, mode);
    if (result >= 0 && (flags & O_DIRECTORY)) {
        struct stat64 st;
        error = 0;
        if (fstat64(result, &st) < 0) error = errno;
        else if (!S_ISDIR(st.st_mode)) error = ENOTDIR;
        if (error) { close(result); result = -1; errno = error; }
    }
    if (result >= 0 && (flags & O_DIRECTORY) && !(flags & O_NONBLOCK)) {
        int bits = fcntl(result, F_GETFL);
        if (bits < 0 || fcntl(result, F_SETFL, bits & ~O_NONBLOCK) < 0) {
            error = errno; close(result); result = -1; errno = error;
        }
    }
    if (result >= 0 && (flags & O_CLOEXEC) && fcntl(result, F_SETFD, FD_CLOEXEC) < 0) {
        error = errno; close(result); result = -1; errno = error;
    }
    return result;
}
int openat(int dirfd, const char *pathname, int flags, ...)
{
    mode_t mode = 0;
    if (flags & O_CREAT) { va_list ap; va_start(ap, flags); mode = (mode_t)va_arg(ap, int); va_end(ap); }
    return openat_common(dirfd, pathname, flags, mode, 0);
}
int openat64(int dirfd, const char *pathname, int flags, ...)
{
    mode_t mode = 0;
    if (flags & O_CREAT) { va_list ap; va_start(ap, flags); mode = (mode_t)va_arg(ap, int); va_end(ap); }
    return openat_common(dirfd, pathname, flags, mode, 1);
}

int
mkdirat(int dirfd, const char *name, mode_t mode)
{
    char buf[PATH_MAX];
    name = at_path(dirfd, name, buf);
    return name ? mkdir(name, mode) : -1;
}

int
renameat(int fromfd, const char *from, int tofd, const char *to)
{
    char a[PATH_MAX], b[PATH_MAX];
    if (!(from = at_path(fromfd, from, a)) || !(to = at_path(tofd, to, b))) return -1;
    return rename(from, to);
}

int
unlinkat(int dirfd, const char *name, int flags)
{
    char buf[PATH_MAX];
    if (flags & ~AT_REMOVEDIR) { errno = EINVAL; return -1; }
    if (!(name = at_path(dirfd, name, buf))) return -1;
    return flags ? rmdir(name) : unlink(name);
}

int
fstatat(int dirfd, const char *name, struct stat *out, int flags)
{
    char buf[PATH_MAX];
    if (flags & ~AT_SYMLINK_NOFOLLOW) { errno = EINVAL; return -1; }
    if (!(name = at_path(dirfd, name, buf))) return -1;
    return flags ? lstat(name, out) : stat(name, out);
}

int
fstatat64(int dirfd, const char *name, struct stat64 *out, int flags)
{
    char buf[PATH_MAX];
    if (flags & ~AT_SYMLINK_NOFOLLOW) { errno = EINVAL; return -1; }
    if (!(name = at_path(dirfd, name, buf))) return -1;
    return flags ? lstat64(name, out) : stat64(name, out);
}

int
fchownat(int dirfd, const char *name, uid_t owner, gid_t group, int flags)
{
    char buf[PATH_MAX];
    if (flags & ~AT_SYMLINK_NOFOLLOW) { errno = EINVAL; return -1; }
    if (!(name = at_path(dirfd, name, buf))) return -1;
    return flags ? lchown(name, owner, group) : chown(name, owner, group);
}

int
fchmodat(int dirfd, const char *name, mode_t mode, int flags)
{
    char buf[PATH_MAX];
    if (flags & ~AT_SYMLINK_NOFOLLOW) { errno = EINVAL; return -1; }
    if (flags) { errno = ENOTSUP; return -1; }
    name = at_path(dirfd, name, buf);
    return name ? chmod(name, mode) : -1;
}

ssize_t
readlinkat(int dirfd, const char *name, char *out, size_t size)
{
    char buf[PATH_MAX];
    name = at_path(dirfd, name, buf);
    return name ? readlink(name, out, size) : -1;
}

int
symlinkat(const char *target, int dirfd, const char *name)
{
    char buf[PATH_MAX];
    name = at_path(dirfd, name, buf);
    return name ? symlink(target, name) : -1;
}

int
linkat(int fromfd, const char *from, int tofd, const char *to, int flags)
{
    char a[PATH_MAX], b[PATH_MAX];
    if (flags & ~AT_SYMLINK_FOLLOW) { errno = EINVAL; return -1; }
    if (flags) { errno = ENOTSUP; return -1; }
    if (!(from = at_path(fromfd, from, a)) || !(to = at_path(tofd, to, b))) return -1;
    return link(from, to);
}

/* Opt-in only: legacy callers may run without SSTvfs. */
int
sst_vfs_linkat(int fromfd, const char *from, int tofd, const char *to, int flags)
{
    char a[PATH_MAX], b[PATH_MAX];
    if (flags & ~AT_SYMLINK_FOLLOW) { errno = EINVAL; return -1; }
    if (flags) { errno = ENOTSUP; return -1; }
    if (!(from = at_path(fromfd, from, a)) || !(to = at_path(tofd, to, b))) return -1;
    {
        struct sstvfs_pair names = {from, to};
        int ctl = sst_control(), result, saved;
        if (ctl < 0) return -1;
        result = ioctl(ctl, SSTVFS_LINKAT, &names);
        saved = errno; close(ctl); errno = saved;
        return result;
    }
}

int
faccessat(int dirfd, const char *name, int mode, int flags)
{
    char buf[PATH_MAX];
    if (flags & ~(AT_EACCESS|AT_SYMLINK_NOFOLLOW)) { errno = EINVAL; return -1; }
    if ((flags & AT_SYMLINK_NOFOLLOW) ||
        ((flags & AT_EACCESS) && (getuid() != geteuid() || getgid() != getegid()))) {
        errno = ENOTSUP;
        return -1;
    }
    name = at_path(dirfd, name, buf);
    return name ? access(name, mode) : -1;
}

int solcompat_with_dirfd(int fd, const char *name,
                         int (*action)(const char *, void *), void *arg)
{
    char buf[PATH_MAX];
    name = at_path(fd, name, buf);
    return name ? action(name, arg) : -1;
}

int mkfifoat(int fd, const char *name, mode_t mode)
{
    char buf[PATH_MAX];
    name = at_path(fd, name, buf);
    return name ? mkfifo(name, mode) : -1;
}

int mknodat(int fd, const char *name, mode_t mode, dev_t device)
{
    char buf[PATH_MAX];
    name = at_path(fd, name, buf);
    return name ? mknod(name, mode, device) : -1;
}

int sst_vfs_ready(void)
{
    int ctl = sst_control();
    if (ctl < 0) return -1;
    return close(ctl);
}

int sst_vfs_open(const char *name, int flags, ...)
{
    mode_t mode = 0;
    if (flags & O_CREAT) { va_list ap; va_start(ap, flags); mode = va_arg(ap, int); va_end(ap); }
    if (flags & SSTVFS_NOFOLLOW)
        return sst_openat(AT_FDCWD, name, flags, mode, 0);
    return openat_common(AT_FDCWD, name, flags, mode, 0);
}

int sst_vfs_open64(const char *name, int flags, ...)
{
    mode_t mode = 0;
    if (flags & O_CREAT) { va_list ap; va_start(ap, flags); mode = va_arg(ap, int); va_end(ap); }
    if (flags & SSTVFS_NOFOLLOW)
        return sst_openat(AT_FDCWD, name, flags, mode, 1);
    return openat_common(AT_FDCWD, name, flags, mode, 1);
}

int sst_vfs_openat(int dirfd, const char *name, int flags, ...)
{
    mode_t mode = 0;
    if (flags & O_CREAT) { va_list ap; va_start(ap, flags); mode = va_arg(ap, int); va_end(ap); }
    if (flags & SSTVFS_NOFOLLOW)
        return sst_openat(dirfd, name, flags, mode, 0);
    return openat_common(dirfd, name, flags, mode, 0);
}

int sst_vfs_openat64(int dirfd, const char *name, int flags, ...)
{
    mode_t mode = 0;
    if (flags & O_CREAT) { va_list ap; va_start(ap, flags); mode = va_arg(ap, int); va_end(ap); }
    if (flags & SSTVFS_NOFOLLOW)
        return sst_openat(dirfd, name, flags, mode, 1);
    return openat_common(dirfd, name, flags, mode, 1);
}
