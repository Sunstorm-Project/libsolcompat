#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#include <stdlib.h>
#include <stdio.h>
#include <errno.h>
#include <limits.h>
#include <string.h>

#define CHECK(expr) do { if (!(expr)) { fprintf(stderr, "failed line %d: %s\n", __LINE__, #expr); ++failures; } } while (0)

int main(void)
{
    char path[] = "/var/tmp/solcompat-space-XXXXXX";
    char byte;
    int failures = 0, ends[2];
    int fd = mkstemp(path);
    if (fd < 0) return 2;
    int ro = open(path, O_RDONLY);
    unlink(path);
    if (ro < 0 || pipe(ends)) return 2;
    off_t beyond = 8388608;
    off_t maximum = LONG_MAX;
#if _FILE_OFFSET_BITS == 64
    beyond += (off_t)1 << 32;
    maximum = LLONG_MAX;
#endif
    struct stat st;
    CHECK(write(fd, "X", 1) == 1);
    int rc = posix_fallocate(fd, beyond, 4096);
    CHECK(rc == EINVAL);
    CHECK(fstat(fd, &st) == 0 && st.st_size == 1);
    CHECK(posix_fallocate(fd, 0, 1) == EINVAL);
    CHECK(posix_fallocate(fd, maximum, 1) == EFBIG);
    CHECK(posix_fallocate(ro, 0, 1) == EBADF);
    CHECK(posix_fallocate(-1, 0, 1) == EBADF);
    CHECK(posix_fallocate(ends[1], 0, 1) == ESPIPE);
    CHECK(posix_fadvise(fd, beyond, 0, POSIX_FADV_RANDOM) == 0);
    CHECK(posix_fadvise(fd, 0, -1, POSIX_FADV_NORMAL) == EINVAL);
    CHECK(posix_fadvise(fd, 0, 1, -1) == EINVAL);
    CHECK(posix_fadvise(-1, 0, 1, POSIX_FADV_NORMAL) == EBADF);
    CHECK(posix_fadvise(ends[0], 0, 0, POSIX_FADV_NORMAL) == ESPIPE);
    /* GCC 15.3 module.cc grows its mapping with ftruncate on EINVAL. */
    CHECK(rc == EINVAL && ftruncate(fd, beyond + 4096) == 0);
    CHECK(fstat(fd, &st) == 0 && st.st_size == beyond + 4096);
    CHECK(pread(fd, &byte, 1, 0) == 1 && byte == 'X');
    close(ends[0]); close(ends[1]); close(ro); close(fd);
    return !!failures;
}
