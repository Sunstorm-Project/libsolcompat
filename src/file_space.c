/* File-range APIs return error numbers directly. Solaris 7 reserves the
 * F_ALLOCSP command number but has no supported space reservation operation. */
#undef _FILE_OFFSET_BITS
#define _FILE_OFFSET_BITS 32
#define _LARGEFILE64_SOURCE 1
#include <sys/stat.h>
#include <fcntl.h>
#include <errno.h>
#include <limits.h>

static int
allocation_status(int fd, off64_t offset, off64_t len, off64_t maximum)
{
    struct stat64 st;
    int flags;
    if (offset < 0 || len <= 0) return EINVAL;
    if (len > maximum - offset) return EFBIG;
    flags = fcntl(fd, F_GETFL);
    if (flags < 0) return errno;
    if (fstat64(fd, &st) < 0) return errno;
    if (S_ISFIFO(st.st_mode)) return ESPIPE;
    if ((flags & O_ACCMODE) == O_RDONLY) return EBADF;
    if (!S_ISREG(st.st_mode)) return ENODEV;
    return EINVAL;  /* Unsupported filesystem operation (POSIX). */
}

int posix_fallocate(int fd, off_t offset, off_t len)
{
    int saved = errno;
    int rc = allocation_status(fd, offset, len, LONG_MAX);
    errno = saved;
    return rc;
}

int posix_fallocate64(int fd, off64_t offset, off64_t len)
{
    int saved = errno;
    int rc = allocation_status(fd, offset, len, LLONG_MAX);
    errno = saved;
    return rc;
}

int posix_fadvise64(int fd, off64_t offset, off64_t len, int advice)
{
    struct stat64 st;
    /* Solaris 7 does not use the hints for read-ahead. */
    if (offset < 0 || len < 0 || advice < 0 || advice > 5) return EINVAL;
    int saved = errno;
    if (fstat64(fd, &st) < 0) { int rc = errno; errno = saved; return rc; }
    return S_ISFIFO(st.st_mode) ? ESPIPE : 0;
}

int posix_fadvise(int fd, off_t offset, off_t len, int advice)
{
    return posix_fadvise64(fd, offset, len, advice);
}
