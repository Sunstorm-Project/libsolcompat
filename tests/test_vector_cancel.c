#undef _FILE_OFFSET_BITS
#define _FILE_OFFSET_BITS 32
#define _LARGEFILE64_SOURCE 1
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/uio.h>
#include <unistd.h>

/* Pause the final scalar read at a cancellation point. The wrapper lets
 * the parent act after staging is ready, without depending on disk speed. */
static int ready[2], wait_pipe[2], target;
ssize_t pread64(int fd, void *buf, size_t length, off64_t offset)
{
    char ch = 'x';
    if (fd != target || length != 18000 || offset != 7) return -1;
    if (write(ready[1], &ch, 1) != 1) return -1;
    return read(wait_pipe[0], buf, 1);
}

static void *reader(void *arg)
{
    char a[9001], b[9001];
    struct iovec vec[] = {{a, 9000}, {b, 9000}};
    (void)arg;
    preadv(target, vec, 2, 7);
    return NULL;
}

int main(void)
{
    pthread_t thread;
    char ch;
    void *status;
    int before, after;
    alarm(15);
    target = open("/dev/null", O_RDONLY);
    if (target < 0 || pipe(ready) || pipe(wait_pipe)) return 1;
    before = dup(target);
    if (before < 0 || close(before)) return 1;
    if (pthread_create(&thread, NULL, reader, NULL) ||
        read(ready[0], &ch, 1) != 1 || pthread_cancel(thread) ||
        pthread_join(thread, &status) || status != PTHREAD_CANCELED)
        return 2;
    after = dup(target);
    if (after != before) {
        fprintf(stderr, "file descriptors retained after cancellation (%d, %d)\n", before, after);
        return 3;
    }
    puts("Cancelled vector read released its staging descriptors");
    return 0;
}
