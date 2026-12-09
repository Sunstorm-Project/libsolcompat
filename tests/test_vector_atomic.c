#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/uio.h>
#include <sys/wait.h>
#include <unistd.h>

enum { pieces = 8, width = 64, record_size = pieces * width, attempts = 3000 };

/* The scalar peer uses the same open file description as the vector caller.
 * Every complete record contains one byte repeated throughout. */
static int race(int fd, int vector_writer)
{
    char record[record_size], segments[pieces][width + 1], token;
    struct iovec vec[pieces];
    int gate[2], status, mixed = 0;
    pid_t child;
    memset(record, 'A', sizeof(record));
    if (pwrite(fd, record, sizeof(record), 0) != sizeof(record) || pipe(gate))
        return 1;
    for (int j = 0; j < pieces; ++j) {
        vec[j].iov_base = segments[j];
        vec[j].iov_len = width;
    }
    child = fork();
    if (!child) {
        close(gate[1]);
        if (read(gate[0], &token, 1) != 1) _exit(1);
        close(gate[0]);
        for (int i = 0; i < attempts; ++i) {
            char value = i % 2 ? 'A' : 'B';
            if (vector_writer) {
                memset(segments, value, sizeof(segments));
                if (pwritev(fd, vec, pieces, 0) != record_size) _exit(2);
            } else {
                memset(record, value, sizeof(record));
                if (pwrite(fd, record, sizeof(record), 0) != record_size) _exit(3);
            }
        }
        _exit(0);
    }
    close(gate[0]);
    if (child < 0 || write(gate[1], "x", 1) != 1) return 1;
    close(gate[1]);
    for (int i = 0; i < attempts; ++i) {
        if (vector_writer) {
            if (pread(fd, record, sizeof(record), 0) != record_size) return 1;
        } else {
            if (preadv(fd, vec, pieces, 0) != record_size) return 1;
            for (int j = 0; j < pieces; ++j)
                memcpy(record + j * width, segments[j], width);
        }
        if (memcmp(record, record + 1, sizeof(record) - 1)) ++mixed;
    }
    if (waitpid(child, &status, 0) != child || !WIFEXITED(status) ||
        WEXITSTATUS(status)) return 1;
    printf("%s: %d mixed records in %d reads\n",
           vector_writer ? "pwritev" : "preadv", mixed, attempts);
    return mixed != 0;
}

int main(void)
{
    char name[] = "/tmp/solcompat-vector-XXXXXX";
    int fd = mkstemp(name);
    if (fd < 0 || unlink(name)) return 1;
    int failed = race(fd, 1);
    failed |= race(fd, 0);
    return failed || close(fd);
}
