/*
 * at_funcs.c — *at() directory-relative function emulation
 *
 * Solaris 7 has no *at() functions (openat, mkdirat, etc.).
 * We emulate them with a mutex-protected fchdir dance:
 *   1. Lock mutex
 *   2. Save current directory (fchdir from open("."))
 *   3. fchdir(dirfd)
 *   4. Perform the operation with the relative path
 *   5. fchdir back to saved directory
 *   6. Unlock mutex
 *
 * This is safe for single-threaded code.  Multi-threaded code gets
 * serialized among these wrappers. External relative-path operations
 * and chdir calls can still observe or race the process-wide cwd.
 */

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
#include <pthread.h>
#include <limits.h>

/* Forward declarations for our own functions */
extern int solcompat_snprintf(char *, size_t, const char *, ...);
extern size_t strlcpy(char *, const char *, size_t);

/*
 * AT_FDCWD must match the value used by gnulib in GNU coreutils,
 * tar, grep, etc. — which is -3041965 (the Solaris 9+ value).
 * We also accept -100 (the Linux value) at runtime.
 */
#ifndef AT_FDCWD
#define AT_FDCWD (-3041965)
#endif
#define AT_FDCWD_LINUX (-100)
#ifndef AT_SYMLINK_NOFOLLOW
#define AT_SYMLINK_NOFOLLOW 0x100
#endif
#ifndef AT_REMOVEDIR
#define AT_REMOVEDIR 0x200
#endif

/* Check if dirfd represents "current working directory" */
#ifndef AT_EACCESS
#define AT_EACCESS 0x10
#endif
#define IS_AT_FDCWD(fd) ((fd) == AT_FDCWD || (fd) == AT_FDCWD_LINUX)

static pthread_mutex_t at_mutex = PTHREAD_MUTEX_INITIALIZER;

/*
 * Enter the directory referenced by dirfd, saving the current directory.
 * Returns a file descriptor for the saved directory, or -1 on error.
 * If dirfd is AT_FDCWD or the path is absolute, saves cwd but doesn't chdir.
 */
static int
at_enter(int dirfd, const char *path)
{
    int saved_fd;

    pthread_mutex_lock(&at_mutex);

    saved_fd = open(".", O_RDONLY);
    if (saved_fd < 0) {
        pthread_mutex_unlock(&at_mutex);
        return -1;
    }

    if (path && path[0] == '/') {
        /* Absolute path — no need to chdir */
        return saved_fd;
    }

    if (!IS_AT_FDCWD(dirfd)) {
        if (fchdir(dirfd) < 0) {
            int error = errno;
            close(saved_fd);
            pthread_mutex_unlock(&at_mutex);
            errno = error;
            return -1;
        }
    }

    return saved_fd;
}

static int
at_leave(int saved_fd)
{
    int error = errno, result = 0;
    if (saved_fd >= 0) {
        if (fchdir(saved_fd) < 0) { error = errno; result = -1; }
        close(saved_fd);
    }
    pthread_mutex_unlock(&at_mutex);
    errno = error;
    return result;
}

/*
 * Resolve a dirfd to a directory path string.
 * Solaris 7 /proc/self/fd/N entries are NOT symlinks (readlink fails),
 * so we use fchdir + getcwd instead.
 * Returns 0 on success, -1 on error.
 * NOTE: Does its own open(".")/fchdir dance internally — caller must
 *       NOT hold at_mutex (or must be prepared for nested open/fchdir).
 */
static int
resolve_dirfd_path(int dirfd, char *buf, size_t bufsiz)
{
    int saved, error;
    char *p;

    saved = open(".", O_RDONLY);
    if (saved < 0)
        return -1;

    if (fchdir(dirfd) < 0) {
        error = errno; close(saved); errno = error; return -1;
    }

    p = getcwd(buf, bufsiz); error = errno;
    if (fchdir(saved) < 0) { p = NULL; error = errno; }
    close(saved); errno = error;
    return (p != NULL) ? 0 : -1;
}

static int
openat_common(int dirfd, const char *pathname, int flags, mode_t mode, int large)
{
    int saved, result, error, kernel_flags;
    /* Solaris 7 has no atomic final-component O_NOFOLLOW support. */
    if (flags & O_NOFOLLOW) { errno = ENOTSUP; return -1; }
    /* Do not truncate/create a file while emulating a directory check.
     * The read-only form uses NONBLOCK so a FIFO cannot hang before fstat. */
    if ((flags & O_DIRECTORY) && ((flags & O_ACCMODE) != O_RDONLY ||
        (flags & (O_CREAT|O_TRUNC)))) { errno = ENOTSUP; return -1; }
    kernel_flags = flags & ~(O_CLOEXEC|O_DIRECTORY);
    if (flags & O_DIRECTORY) kernel_flags |= O_NONBLOCK;
    saved = at_enter(dirfd, pathname);
    if (saved < 0) return -1;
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
    if (at_leave(saved) < 0) {
        error = errno; if (result >= 0) close(result); errno = error; return -1;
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
mkdirat(int dirfd, const char *pathname, mode_t mode)
{
    int saved, result;

    saved = at_enter(dirfd, pathname);
    if (saved < 0)
        return -1;

    result = mkdir(pathname, mode);

    if (at_leave(saved) < 0) return -1;
    return result;
}

int
renameat(int olddirfd, const char *oldpath,
         int newdirfd, const char *newpath)
{
    /*
     * This is harder — we need both paths resolved.
     * Strategy: resolve oldpath first, then chdir for newpath.
     * If both are relative to different dirfds, we need full paths.
     */
    char old_full[1024], new_full[1024];
    int result;

    /* Simple case: both AT_FDCWD */
    if (IS_AT_FDCWD(olddirfd) && IS_AT_FDCWD(newdirfd))
        return rename(oldpath, newpath);

    pthread_mutex_lock(&at_mutex);

    /* Resolve old path */
    if (oldpath[0] == '/' || IS_AT_FDCWD(olddirfd)) {
        if (strlcpy(old_full, oldpath, sizeof old_full) >= sizeof old_full) goto too_long;
    } else {
        char dirpath[1024];
        if (resolve_dirfd_path(olddirfd, dirpath, sizeof(dirpath)) < 0) {
            pthread_mutex_unlock(&at_mutex);
            return -1;
        }
        if (solcompat_snprintf(old_full, sizeof old_full, "%s/%s", dirpath, oldpath) >= (int)sizeof old_full) goto too_long;
    }

    /* Resolve new path */
    if (newpath[0] == '/' || IS_AT_FDCWD(newdirfd)) {
        if (strlcpy(new_full, newpath, sizeof new_full) >= sizeof new_full) goto too_long;
    } else {
        char dirpath[1024];
        if (resolve_dirfd_path(newdirfd, dirpath, sizeof(dirpath)) < 0) {
            pthread_mutex_unlock(&at_mutex);
            return -1;
        }
        if (solcompat_snprintf(new_full, sizeof new_full, "%s/%s", dirpath, newpath) >= (int)sizeof new_full) goto too_long;
    }

    result = rename(old_full, new_full);
    pthread_mutex_unlock(&at_mutex);

    return result;
too_long:
    pthread_mutex_unlock(&at_mutex);
    errno = ENAMETOOLONG;
    return -1;
}

int
unlinkat(int dirfd, const char *pathname, int flags)
{
    int saved, result;

    if (flags & ~AT_REMOVEDIR) { errno = EINVAL; return -1; }
    saved = at_enter(dirfd, pathname);
    if (saved < 0)
        return -1;

    if (flags & AT_REMOVEDIR)
        result = rmdir(pathname);
    else
        result = unlink(pathname);

    if (at_leave(saved) < 0) return -1;
    return result;
}

int
fstatat(int dirfd, const char *pathname, struct stat *buf, int flags)
{
    int saved, result;

    if (flags & ~AT_SYMLINK_NOFOLLOW) { errno = EINVAL; return -1; }
    saved = at_enter(dirfd, pathname);
    if (saved < 0)
        return -1;

    if (flags & AT_SYMLINK_NOFOLLOW)
        result = lstat(pathname, buf);
    else
        result = stat(pathname, buf);

    if (at_leave(saved) < 0) return -1;
    return result;
}

int
fstatat64(int dirfd, const char *pathname, struct stat64 *buf, int flags)
{
    int saved, result;

    if (flags & ~AT_SYMLINK_NOFOLLOW) { errno = EINVAL; return -1; }
    saved = at_enter(dirfd, pathname);
    if (saved < 0)
        return -1;

    if (flags & AT_SYMLINK_NOFOLLOW)
        result = lstat64(pathname, buf);
    else
        result = stat64(pathname, buf);

    if (at_leave(saved) < 0) return -1;
    return result;
}


int
fchownat(int dirfd, const char *pathname,
          uid_t owner, gid_t group, int flags)
{
    int saved, result;

    if (flags & ~AT_SYMLINK_NOFOLLOW) { errno = EINVAL; return -1; }
    saved = at_enter(dirfd, pathname);
    if (saved < 0)
        return -1;

    if (flags & AT_SYMLINK_NOFOLLOW)
        result = lchown(pathname, owner, group);
    else
        result = chown(pathname, owner, group);

    if (at_leave(saved) < 0) return -1;
    return result;
}

int
fchmodat(int dirfd, const char *pathname, mode_t mode, int flags)
{
    int saved, result;
    if (flags & ~AT_SYMLINK_NOFOLLOW) { errno = EINVAL; return -1; }
    if (flags) { errno = ENOTSUP; return -1; }

    saved = at_enter(dirfd, pathname);
    if (saved < 0)
        return -1;

    result = chmod(pathname, mode);

    if (at_leave(saved) < 0) return -1;
    return result;
}

ssize_t
readlinkat(int dirfd, const char *pathname, char *buf, size_t bufsiz)
{
    int saved;
    ssize_t result;

    saved = at_enter(dirfd, pathname);
    if (saved < 0)
        return -1;

    result = readlink(pathname, buf, bufsiz);

    if (at_leave(saved) < 0) return -1;
    return result;
}

int
symlinkat(const char *target, int newdirfd, const char *linkpath)
{
    int saved, result;

    saved = at_enter(newdirfd, linkpath);
    if (saved < 0)
        return -1;

    result = symlink(target, linkpath);

    if (at_leave(saved) < 0) return -1;
    return result;
}

int
linkat(int olddirfd, const char *oldpath,
       int newdirfd, const char *newpath, int flags)
{
    char old_full[1024], new_full[1024];
    int result;

    if (flags & ~AT_SYMLINK_FOLLOW) { errno = EINVAL; return -1; }
    if (flags) { errno = ENOTSUP; return -1; }

    pthread_mutex_lock(&at_mutex);

    /* Resolve old path */
    if (oldpath[0] == '/' || IS_AT_FDCWD(olddirfd)) {
        if (strlcpy(old_full, oldpath, sizeof old_full) >= sizeof old_full) goto too_long;
    } else {
        char dirpath[1024];
        if (resolve_dirfd_path(olddirfd, dirpath, sizeof(dirpath)) < 0) {
            pthread_mutex_unlock(&at_mutex);
            return -1;
        }
        if (solcompat_snprintf(old_full, sizeof old_full, "%s/%s", dirpath, oldpath) >= (int)sizeof old_full) goto too_long;
    }

    /* Resolve new path */
    if (newpath[0] == '/' || IS_AT_FDCWD(newdirfd)) {
        if (strlcpy(new_full, newpath, sizeof new_full) >= sizeof new_full) goto too_long;
    } else {
        char dirpath[1024];
        if (resolve_dirfd_path(newdirfd, dirpath, sizeof(dirpath)) < 0) {
            pthread_mutex_unlock(&at_mutex);
            return -1;
        }
        if (solcompat_snprintf(new_full, sizeof new_full, "%s/%s", dirpath, newpath) >= (int)sizeof new_full) goto too_long;
    }

    result = link(old_full, new_full);
    pthread_mutex_unlock(&at_mutex);

    return result;
too_long:
    pthread_mutex_unlock(&at_mutex);
    errno = ENAMETOOLONG;
    return -1;
}

int
faccessat(int dirfd, const char *pathname, int mode, int flags)
{
    int saved, result;
    if (flags & ~(AT_EACCESS|AT_SYMLINK_NOFOLLOW)) { errno = EINVAL; return -1; }
    if (flags) { errno = ENOTSUP; return -1; }

    saved = at_enter(dirfd, pathname);
    if (saved < 0)
        return -1;

    result = access(pathname, mode);

    if (at_leave(saved) < 0) return -1;
    return result;
}
