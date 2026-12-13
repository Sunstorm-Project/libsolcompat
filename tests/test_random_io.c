/* Inject partial/interrupted provider I/O into the actual implementation. */
#include <stdint.h>
#include <stdarg.h>
#include <stdio.h>
#include <sys/random.h>
#include <sys/wait.h>
/* Load the installed socket redirect before substituting the test provider. */
#include <sys/socket.h>
int io_connect(int, const struct sockaddr *, socklen_t);
#undef socket
int io_socket(int, int, int);
#define open io_open
#define read io_read
#define write io_write
#define close io_close
#define socket io_socket
#define connect io_connect
#define fcntl io_fcntl
#define gethrtime io_hrtime
#include "../src/random.c"
#undef open
#undef read
#undef write
#undef close
#undef socket
#undef connect
#undef fcntl
#undef gethrtime
static int scenario, reads, writes, open_flags, socket_flags, used_urandom, calls;
static unsigned char command[2]; static int command_bytes; static char connected_path[256];
int io_open(const char *p, int flags, ...) {
    ++calls; open_flags = flags;
    if (scenario == 18) { errno = EINTR; return -1; }
    if (!strcmp(p, "/dev/urandom")) used_urandom = 1;
    if (scenario < 6 || scenario == 12 || scenario == 13 || scenario == 14) return 90;
    errno = ENOENT; return -1;
}
int io_socket(int a, int b, int c) {
    (void)a; (void)b; (void)c; ++calls;
    if (scenario >= 6 && scenario != 12 && scenario != 13 && scenario != 14) return 91;
    errno = ENOENT; return -1;
}
int io_connect(int fd, const struct sockaddr *p, socklen_t n) {
    (void)fd; (void)n;
    strcpy(connected_path, ((const struct sockaddr_un *)p)->sun_path);
    if (scenario == 15) { errno = EINPROGRESS; return -1; }
    return 0;
}
int io_fcntl(int fd, int cmd, ...) {
    __builtin_va_list ap; int v;
    if (cmd == F_GETFL) return 0;
    __builtin_va_start(ap, cmd); v = __builtin_va_arg(ap, int); __builtin_va_end(ap);
    if (fd == 91 && cmd == F_SETFL) socket_flags = v;
    return 0;
}
int io_close(int fd) { (void)fd; return 0; }
ssize_t io_write(int fd, const void *buf, size_t n) {
    size_t take = n; (void)fd;
    if (scenario == 7 && writes++ == 0) { errno = EINTR; return -1; }
    if (scenario == 6) take = 1;
    if (command_bytes + take > 2) { errno = EIO; return -1; }
    memcpy(command + command_bytes, buf, take); command_bytes += take;
    return (ssize_t)take;
}
ssize_t io_read(int fd, void *buf, size_t n) {
    int index = reads++;
    if (!buf) { errno = EFAULT; return -1; }
    if (fd == 90) {
        if (scenario == 2) { errno = EAGAIN; return -1; }
        if (scenario == 12 && !index) { errno = EINTR; return -1; }
        if (scenario == 14 && !index) { errno = EINTR; return -1; }
        if (scenario == 1) { if (!index) n = 3; else { errno = EIO; return -1; } }
        memset(buf, 0x5a, n); return (ssize_t)n;
    }
    if (scenario == 7 && !index) { errno = EINTR; return -1; }
    if (scenario == 8) return 0;
    if (scenario == 9 || scenario == 10 || scenario == 17) {
        if (!index) { *(unsigned char *)buf = scenario != 10 ? 5 : 0; return 1; }
        if (index == 1) { if (n > 5) n = 5; memset(buf, 0x5a, n); return n; }
        errno = EAGAIN; return -1;
    }
    if (n > 3) n = 3;
    memset(buf, 0x5a, n); return (ssize_t)n;
}
long long io_hrtime(void) { return 123456789; }
static int run(void) {
    unsigned char buf[600]; ssize_t n;
    if (scenario == 0) { errno = 0; return getrandom(buf, 4, 0x8000) != -1 || errno != EINVAL || calls; }
    if (scenario == 1) return getrandom(buf, 512, 0) != 3;
    if (scenario == 2) { n = getrandom(buf, 4, GRND_NONBLOCK); return n != -1 || errno != EAGAIN || !(open_flags & O_NONBLOCK); }
    if (scenario == 3) return getrandom(buf, 4, GRND_RANDOM) != 4 || used_urandom;
    if (scenario == 4) { n = getrandom(buf, 4, GRND_RANDOM|GRND_INSECURE); return n != -1 || errno != EINVAL || calls; }
    if (scenario == 5) return getrandom(buf, 0, 0) != 0 || calls;
    if (scenario == 6 || scenario == 7) return getentropy(buf, 32) || command_bytes != 2 || command[0] != 2 || command[1] != 32;
    if (scenario == 8) { n = getrandom(buf, 32, 0); return n != -1 || errno != EIO; }
    if (scenario == 9) return getrandom(buf, 32, GRND_NONBLOCK) != 5 || command[0] != 1 || !(socket_flags & O_NONBLOCK);
    if (scenario == 10) { n = getrandom(buf, 32, GRND_NONBLOCK); return n != -1 || errno != EAGAIN || command[0] != 1; }
    if (scenario == 11) { n = getrandom(buf, 4, GRND_RANDOM); return n != -1 || errno != ENOTSUP || command_bytes; }
    if (scenario == 12) { n = getrandom(buf, 512, 0); return n != -1 || errno != EINTR; }
    if (scenario == 13) { n = getrandom(NULL, 1, 0); return n != -1 || errno != EFAULT; }
    if (scenario == 14) return getentropy(buf, 4) != 0;
    if (scenario == 16) {
        if (geteuid() != 0 || setreuid(12345, 0) != 0) return 77;
        setenv("SOLCOMPAT_EGD_SOCKET", "/tmp/untrusted-entropy", 1);
        n = getrandom(buf, 4, 0);
        return n != -1 || connected_path[0] != 0;
    }
    if (scenario == 18) { n = getrandom(buf, 4, GRND_RANDOM); return n != -1 || errno != EINTR; }
    if (scenario == 17) return getrandom(buf, 32, GRND_INSECURE) != 5 || command[0] != 1 || !(socket_flags & O_NONBLOCK);
    n = getrandom(buf, 32, GRND_NONBLOCK); return n != -1 || errno != EAGAIN;
}
int main(void) {
    if (setenv("SOLCOMPAT_EGD_SOCKET", "/tmp/mock-entropy", 1)) return 1;
    int i, failures = 0;
    unsetenv("SOLCOMPAT_ALLOW_WEAK_RANDOM");
    for (i = 0; i < 19; ++i) {
        pid_t p; int status; scenario = i; p = fork();
        if (p == 0) _exit(run());
        if (p < 0 || waitpid(p, &status, 0) != p) return 2;
        if (WIFEXITED(status) && WEXITSTATUS(status) == 77) { puts("SKIP privileged EGD path override (requires root)"); continue; }
        if (!WIFEXITED(status) || WEXITSTATUS(status)) { printf("FAIL random I/O scenario %d status=%d\n", i, status); ++failures; }
        else printf("PASS random I/O scenario %d\n", i);
    }
    return failures != 0;
}
