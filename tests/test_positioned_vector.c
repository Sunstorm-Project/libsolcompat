#include <sys/uio.h>
#include <sys/mman.h>
#include <stdio.h>
#include <stdlib.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#include <limits.h>
#include <string.h>

static int boundaries(int fd, off_t offset)
{
    char source[6500], destination[6500], tail = 'z';
    struct iovec vec[3];
    memset(source, 'q', sizeof(source));
    memset(destination, 'x', sizeof(destination));
    vec[0].iov_base = source;
    vec[0].iov_len = sizeof(source);
    vec[1].iov_base = NULL;
    vec[1].iov_len = 0;
    vec[2].iov_base = &tail;
    vec[2].iov_len = 1;
    if (pwritev(fd, vec, 3, offset) != (ssize_t)sizeof(source) + 1) return 1;
    vec[0].iov_base = destination;
    tail = 'x';
    if (preadv(fd, vec, 3, offset) != (ssize_t)sizeof(source) + 1 ||
        memcmp(source, destination, sizeof(source)) || tail != 'z') return 2;
    /* One byte before EOF, then no bytes at EOF. An unused later buffer
     * must be left alone even when its address is inaccessible. */
    vec[0].iov_len = 2;
    vec[2].iov_base = NULL;
    if (preadv(fd, vec, 3, offset + sizeof(source)) != 1 ||
        destination[0] != 'z' || destination[1] != 'q' ||
        preadv(fd, vec, 3, offset + sizeof(source) + 1) != 0) return 3;
    vec[0].iov_base = NULL;
    vec[0].iov_len = 1;
    vec[2].iov_base = &tail;
    if (pwritev(fd, vec, 3, offset) != -1 || errno != EFAULT ||
        preadv(fd, vec, 3, offset) != -1 || errno != EFAULT) return 4;
    int zero = open("/dev/zero", O_RDWR);
    if (zero < 0) return 7;
    char *guard = (char *)mmap(NULL, 4096, PROT_NONE, MAP_PRIVATE, zero, 0);
    close(zero);
    if (guard == MAP_FAILED) return 7;
    vec[0].iov_base = guard;
    errno = 0;
    if (pwritev(fd, vec, 3, offset) != -1 || errno != EFAULT) return 8;
    errno = 0;
    if (preadv(fd, vec, 3, offset) != -1 || errno != EFAULT) return 9;
    if (munmap(guard, 4096)) return 7;
    vec[0].iov_len = (size_t)SSIZE_MAX;
    if (pwritev(fd, vec, 3, offset) != -1 || errno != EINVAL) return 5;
    if (pwritev(fd, NULL, 0, offset) != 0 || preadv(fd, NULL, 0, offset) != 0)
        return 6;
    return 0;
}

int main(void)
{
    char path[] = "/var/tmp/solcompat-vector-XXXXXX";
    char data[] = "ab", result[2] = {0};
    struct iovec vec[2] = {{data, 1}, {data + 1, 1}};
    off_t offset = 9;
    int fd = mkstemp(path);
    if (fd < 0) return 1;
    unlink(path);
#if _FILE_OFFSET_BITS == 64
    offset += ((off_t)1 << 32);
#endif
    if (pwritev(fd, vec, 2, offset) != 2 ||
        lseek(fd, 0, SEEK_END) != offset + 2) {
        fprintf(stderr, "wrong write offset or size\n");
        return 1;
    }
    vec[0].iov_base = result;
    vec[1].iov_base = result + 1;
    if (preadv(fd, vec, 2, offset) != 2 || memcmp(result, data, 2) ||
        lseek(fd, 0, SEEK_CUR) != offset + 2) return 2;
    if (preadv(fd, vec, -1, offset) != -1 || errno != EINVAL) {
        fprintf(stderr, "invalid vector count accepted\n");
        return 3;
    }
    int which = boundaries(fd, offset + 2);
    if (which || lseek(fd, 0, SEEK_CUR) != offset + 2) {
        fprintf(stderr, "vector boundary case %d failed (errno %d)\n", which, errno);
        return 4;
    }
    return close(fd) != 0;
}
