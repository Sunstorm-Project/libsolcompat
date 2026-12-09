/*
 * solcompat/filesystem.h — Missing filesystem functions
 *
 * utimes, futimens, utimensat, flock, scandir, alphasort,
 * fdopendir, posix_fadvise
 */
#ifndef SOLCOMPAT_FILESYSTEM_H
#define SOLCOMPAT_FILESYSTEM_H

#include <sys/types.h>
#include <sys/stat.h>
#include <dirent.h>
#include <fcntl.h>
#include <time.h>
#include <sys/time.h>

#ifdef __cplusplus
extern "C" {
#endif

/* --- utimes --- */
int utimes(const char *path, const struct timeval *tv);

/* --- futimens / utimensat / futimesat --- */
int futimens(int fd, const struct timespec *times);

#ifndef UTIME_NOW
#define UTIME_NOW  ((1l << 30) - 1l)
#define UTIME_OMIT ((1l << 30) - 2l)
#endif
int utimensat(int dirfd, const char *pathname,
              const struct timespec *times, int flags);

/*
 * futimesat — early POSIX-2008 draft API; modern POSIX deprecates it
 * in favour of utimensat with AT_FDCWD.  libuv (and therefore cmake)
 * still calls it.  Implemented as a thin wrapper over utimensat in
 * src/at_funcs.c.
 */
struct timeval; /* forward decl — sys/time.h not pulled in here */
int futimesat(int dirfd, const char *pathname, const struct timeval times[2]);

/* --- flock --- */
#ifndef LOCK_SH
#define LOCK_SH 1
#define LOCK_EX 2
#define LOCK_NB 4
#define LOCK_UN 8
#endif
int flock(int fd, int operation);

/* --- scandir / alphasort --- */
#if defined(_FILE_OFFSET_BITS) && _FILE_OFFSET_BITS == 64
#define _SOLCOMPAT_SCAN_NAME(name) __asm__(#name "64")
#else
#define _SOLCOMPAT_SCAN_NAME(name)
#endif
int scandir(const char *dirp, struct dirent ***namelist,
            int (*filter)(const struct dirent *),
            int (*compar)(const struct dirent **, const struct dirent **)) _SOLCOMPAT_SCAN_NAME(scandir);

int alphasort(const struct dirent **a, const struct dirent **b) _SOLCOMPAT_SCAN_NAME(alphasort);
#undef _SOLCOMPAT_SCAN_NAME
#if defined(_LARGEFILE64_SOURCE)
int scandir64(const char *dirp, struct dirent64 ***namelist,
              int (*filter)(const struct dirent64 *),
              int (*compar)(const struct dirent64 **, const struct dirent64 **));
int alphasort64(const struct dirent64 **a, const struct dirent64 **b);
#endif


/* --- fdopendir --- */
DIR *fdopendir(int fd);

/* --- dirfd --- */
/*
 * dirfd() returns the file descriptor underlying a DIR stream.
 *
 * Solaris 7's DIR structure has dd_fd as a documented first member, but
 * dirfd() itself is not provided as a libc function.  Our implementation
 * simply returns dirp->dd_fd.
 */
int dirfd(DIR *dir_stream);

/* --- posix_fadvise (no-op on Solaris 7) --- */
#ifndef POSIX_FADV_NORMAL
#define POSIX_FADV_NORMAL     0
#define POSIX_FADV_SEQUENTIAL 2
#define POSIX_FADV_RANDOM     1
#define POSIX_FADV_NOREUSE    5
#define POSIX_FADV_WILLNEED   3
#define POSIX_FADV_DONTNEED   4
#endif
#if defined(_FILE_OFFSET_BITS) && _FILE_OFFSET_BITS == 64
#define posix_fadvise posix_fadvise64
#define posix_fallocate posix_fallocate64
#endif
#if defined(_LARGEFILE64_SOURCE)
int posix_fadvise64(int fd, off64_t offset, off64_t len, int advice);
int posix_fallocate64(int fd, off64_t offset, off64_t len);
#endif
int posix_fadvise(int fd, off_t offset, off_t len, int advice);

/* Space reservation is unsupported on Solaris 7. */
int posix_fallocate(int fd, off_t offset, off_t len);

#ifdef __cplusplus
}
#endif

#endif /* SOLCOMPAT_FILESYSTEM_H */
