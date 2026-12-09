/* Solaris 7 supplies scalar positioned I/O. Stage a scattered vector so the
 * entire record passes through one positioned operation on the target. */
#undef _FILE_OFFSET_BITS
#define _FILE_OFFSET_BITS 32
#define _LARGEFILE64_SOURCE 1
#include <sys/uio.h>
#include <unistd.h>
#include <errno.h>
#include <limits.h>

#include <stdlib.h>
#include <stdint.h>
#include <fcntl.h>
#include <pthread.h>
#include <sys/syscall.h>

/* Solaris libc has the pthread stubs but no _getfp. Only a threaded
 * caller can be cancelled and needs the native cleanup frame. */
#pragma weak _getfp

struct staging {
    int pipefd[2];
    void *allocation;
};

static void release_staging(void *arg)
{
    struct staging *stage = arg;
    int saved = errno;
    syscall(SYS_close, stage->pipefd[0]);
    syscall(SYS_close, stage->pipefd[1]);
    free(stage->allocation);
    errno = saved;
}

/* A private pipe lets the kernel check caller memory on copy-in and copy-out.
 * It cannot block for room: start empty, write at most PIPE_BUF and drain it
 * before writing again. Internal copies are not thread cancellation points. */
static ssize_t checked_copy(int pipefd[2], void *to, const void *from, size_t length)
{
    size_t copied = 0;
    if (length && (!to || !from)) {
        errno = EFAULT;
        return -1;
    }
    while (copied < length) {
        size_t chunk = length - copied;
        ssize_t sent, received;
        if (chunk > PIPE_BUF) chunk = PIPE_BUF;
        do {
            sent = syscall(SYS_write, pipefd[1], (const char *)from + copied, chunk);
        } while (sent < 0 && errno == EINTR);
        if (sent <= 0) {
            if (!sent) errno = EIO;
            break;
        }
        while (sent > 0) {
            do {
                received = syscall(SYS_read, pipefd[0], (char *)to + copied, sent);
            } while (received < 0 && errno == EINTR);
            if (received <= 0) {
                if (!received) errno = EIO;
                return copied ? (ssize_t)copied : -1;
            }
            copied += received;
            sent -= received;
        }
    }
    return copied || !length ? (ssize_t)copied : -1;
}

static ssize_t scalar(int fd, void *buf, size_t length, off64_t offset, int writing)
{
    return writing ? pwrite64(fd, buf, length, offset) : pread64(fd, buf, length, offset);
}

static ssize_t vector_io(struct staging *stage, int fd, const struct iovec *iov,
                         int count, off64_t offset, int writing)
{
    struct iovec vec[IOV_MAX];
    char small[1024], *buffer = small;
    size_t length = 0, done = 0;
    void *first = NULL;
    int contiguous = 1;
    ssize_t n;
    size_t bytes = (size_t)count * sizeof(*vec);
    if (checked_copy(stage->pipefd, vec, iov, bytes) != (ssize_t)bytes)
        return -1;
    for (int i = 0; i < count; ++i) {
        if (!vec[i].iov_len) continue;
        if (vec[i].iov_len > (size_t)SSIZE_MAX - length) {
            errno = EINVAL;
            return -1;
        }
        if (!length) first = vec[i].iov_base;
        else if ((uintptr_t)vec[i].iov_base - (uintptr_t)first != length)
            contiguous = 0;
        length += vec[i].iov_len;
    }
    if (contiguous) return scalar(fd, first, length, offset, writing);
    if (length > sizeof(small)) {
        stage->allocation = malloc(length);
        if (!stage->allocation) return -1;
        buffer = stage->allocation;
    }
    if (!writing) {
        n = pread64(fd, buffer, length, offset);
        if (n <= 0) return n;
        length = (size_t)n; /* Scatter only the bytes before EOF. */
    }
    for (int i = 0; done < length; ++i) {
        size_t part = vec[i].iov_len;
        if (part > length - done) part = length - done;
        if (!part) continue;
        if (writing)
            n = checked_copy(stage->pipefd, buffer + done, vec[i].iov_base, part);
        else
            n = checked_copy(stage->pipefd, vec[i].iov_base, buffer + done, part);
        if (n > 0) done += (size_t)n;
        if (n != (ssize_t)part)
            return writing || !done ? -1 : (ssize_t)done;
    }
    return writing ? pwrite64(fd, buffer, done, offset) : (ssize_t)done;
}

static ssize_t
transfer(int fd, const struct iovec *iov, int count, off64_t offset, int writing)
{
    struct staging stage = {{-1, -1}, NULL};
    ssize_t result;
    if (count < 0 || count > IOV_MAX || offset < 0) {
        errno = EINVAL;
        return -1;
    }
    if (!count) return scalar(fd, NULL, 0, offset, writing);
    if (!iov) {
        errno = EFAULT;
        return -1;
    }
    /* Validate before allocating pipe fds, which might reuse an invalid fd. */
    if (fcntl(fd, F_GETFL) < 0 || pipe2(stage.pipefd, O_CLOEXEC) < 0)
        return -1;
    if (_getfp) {
        pthread_cleanup_push(release_staging, &stage);
        result = vector_io(&stage, fd, iov, count, offset, writing);
        pthread_cleanup_pop(0);
    } else {
        result = vector_io(&stage, fd, iov, count, offset, writing);
    }
    release_staging(&stage);
    return result;
}

ssize_t preadv(int fd, const struct iovec *iov, int count, off_t offset)
{
    return transfer(fd, iov, count, offset, 0);
}

ssize_t preadv64(int fd, const struct iovec *iov, int count, off64_t offset)
{
    return transfer(fd, iov, count, offset, 0);
}

ssize_t pwritev(int fd, const struct iovec *iov, int count, off_t offset)
{
    return transfer(fd, iov, count, offset, 1);
}

ssize_t pwritev64(int fd, const struct iovec *iov, int count, off64_t offset)
{
    return transfer(fd, iov, count, offset, 1);
}
