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

static int
openat_common(int dirfd, const char *pathname, int flags, mode_t mode, int large)
{
    char path[PATH_MAX];
    int result, error, kernel_flags;
#ifndef O_NOFOLLOW
    /* Reject the synthetic no-follow bit instead of passing it to open,
     * which can silently follow a symlink on Solaris 7. */
    if (flags & 0x20000) { errno = ENOTSUP; return -1; }
#endif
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
