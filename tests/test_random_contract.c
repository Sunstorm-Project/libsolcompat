/* Inject entropy I/O into the real implementation; no daemon/device needed.
 * This tests error handling and provider consumption, not randomness quality. */
#include <stdint.h>
#include <stdio.h>
#include <sys/wait.h>
#include <signal.h>
#define open audit_open
#define read audit_read
#define close audit_close
#define socket audit_socket
#define gethrtime audit_gethrtime
#include "../src/random.c"
#undef open
#undef read
#undef close
#undef socket
#undef gethrtime

static int source_available;
int audit_open(const char *path, int flags, ...) {
    (void)path; (void)flags;
    if (source_available) return 99;
    errno = ENOENT; return -1;
}
ssize_t audit_read(int fd, void *buf, size_t n) {
    (void)fd;
    if (n > 256) { errno = EINVAL; return -1; }
    memset(buf, 0x5a, n); return (ssize_t)n;
}
int audit_close(int fd) { (void)fd; return 0; }
int audit_socket(int family, int type, int protocol) {
    (void)family; (void)type; (void)protocol; errno = ENOENT; return -1;
}
long long audit_gethrtime(void) { return 123456789; }

int main(void) {
    int scenario, failures = 0;
    unsetenv("SOLCOMPAT_ALLOW_WEAK_RANDOM");
    for (scenario = 0; scenario < 3; ++scenario) {
        pid_t p = fork(); int status;
        if (p == 0) {
            unsigned char bytes[600]; size_t i;
            if (scenario == 0) { arc4random_buf(bytes, sizeof bytes); _exit(1); }
            if (scenario == 1) {
                setenv("SOLCOMPAT_ALLOW_WEAK_RANDOM", "0", 1);
                _exit(getentropy(bytes, 1) == -1 ? 0 : 1);
            }
            source_available = 1;
            arc4random_buf(bytes, sizeof bytes);
            for (i = 0; i < sizeof bytes; ++i) if (bytes[i] != 0x5a) _exit(1);
            if (arc4random() != UINT32_C(0x5a5a5a5a)) _exit(1);
            _exit(0);
        }
        if (p < 0 || waitpid(p, &status, 0) != p) return 2;
        if (scenario == 0 ? !(WIFSIGNALED(status) && WTERMSIG(status) == SIGABRT)
                          : !(WIFEXITED(status) && WEXITSTATUS(status) == 0)) {
            printf("FAIL entropy scenario %d (status %d)\n", scenario, status); ++failures;
        } else printf("PASS entropy scenario %d\n", scenario);
    }
    return failures != 0;
}
