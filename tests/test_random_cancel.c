#include <stdarg.h>
#include <stdio.h>
#include <pthread.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <unistd.h>
#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>

/* Substitute only the native device. The fallback uses a real local EGD
 * socket, with the peer controlling when its one-byte reply arrives. */
enum phase { reply, connecting, requesting };
static enum phase phase;
static int mask_at_cleanup;
static int device[2], ready[2], owned, use_egd, use_entropy, finished, testing;
static int provider_open(const char *name, int flags, ...)
{
    if (!testing) return open(name, flags);
    if (use_egd) {
        errno = ENOENT;
        return -1;
    }
    owned = dup(device[0]);
    if (owned >= 0 && syscall(SYS_write, ready[1], "r", 1) != 1) abort();
    return owned;
}
static int blocked_call(int fd)
{
    char c;
    owned = fd;
    if (write(ready[1], "r", 1) != 1) return -1;
    return read(device[0], &c, 1);
}
static int provider_connect(int fd, const struct sockaddr *addr, socklen_t length)
{
    if (phase == connecting) return blocked_call(fd);
    return connect(fd, addr, length);
}
static ssize_t provider_write(int fd, const void *buf, size_t len)
{
    if (phase == requesting) return blocked_call(fd);
    return write(fd, buf, len);
}
#define connect provider_connect
#define write provider_write
#define open provider_open
#include "../src/random.c"
#undef open
#undef connect
#undef write

static int pipe_mask(void)
{
    sigset_t mask, kernel;
    if (pthread_sigmask(SIG_SETMASK, NULL, &mask) ||
        syscall(SYS_sigprocmask, SIG_SETMASK, NULL, &kernel) < 0) return -1;
    return sigismember(&mask, SIGPIPE) | (sigismember(&kernel, SIGPIPE) << 1);
}

static void observe_mask(void *unused)
{
    (void)unused;
    mask_at_cleanup = pipe_mask();
}

static void *worker(void *unused)
{
    char result = 0;
    (void)unused;
    pthread_cleanup_push(observe_mask, NULL);
    int rc = use_entropy ? getentropy(&result, 1) : (int)getrandom(&result, 1, 0);
    finished = use_entropy && rc == 0 && result == 'q';
    pthread_testcancel();
    pthread_cleanup_pop(0);
    return NULL;
}

/* Record the mask that native Solaris cancellation presents to a user
 * cleanup handler. It may differ from the mask before cancellation. */
static void *native_reader(void *unused)
{
    char c;
    (void)unused;
    pthread_cleanup_push(observe_mask, NULL);
    if (write(ready[1], "r", 1) == 1) (void)read(device[0], &c, 1);
    pthread_cleanup_pop(0);
    return NULL;
}

static int scenario(const char *path)
{
    struct sockaddr_un address;
    pthread_t thread;
    void *status;
    int listener = -1, peer = -1;
    char token, req[2];

    if (use_egd) {
        if (setenv("SOLCOMPAT_EGD_SOCKET", path, 1)) return 1;
        memset(&address, 0, sizeof(address));
        address.sun_family = AF_UNIX;
        strcpy(address.sun_path, path);
        listener = socket(AF_UNIX, SOCK_STREAM, 0);
        if (listener < 0 || bind(listener, (struct sockaddr *)&address, sizeof(address)) ||
            listen(listener, 1)) return 1;
    }
    if (pipe(device) || pipe(ready)) return 1;
    alarm(15);
    if (pthread_create(&thread, NULL, native_reader, NULL) ||
        read(ready[0], &token, 1) != 1 || pthread_cancel(thread) ||
        pthread_join(thread, &status) || status != PTHREAD_CANCELED) return 2;
    int native_mask = mask_at_cleanup;
    mask_at_cleanup = -1;
    testing = 1;
    if (pthread_create(&thread, NULL, worker, NULL)) return 2;
    if (use_egd && phase == reply) {
        peer = accept(listener, NULL, NULL);
        if (peer < 0 || read(peer, req, 1) != 1 || read(peer, req + 1, 1) != 1 ||
            req[0] != 2 || req[1] != 1) return 3;
    } else if (read(ready[0], &token, 1) != 1) return 3;
    if (pthread_cancel(thread)) return 4;
    if (use_entropy && write(use_egd ? peer : device[1], "q", 1) != 1)
        return 5;
    if (pthread_join(thread, &status) || status != PTHREAD_CANCELED) return 6;
    if (use_egd && phase == reply) {
        if (fcntl(peer, F_SETFL, O_NONBLOCK) || read(peer, &token, 1) != 0)
            return 7;
    } else if (fcntl(owned, F_GETFD) != -1 || errno != EBADF) return 7;
    if (native_mask < 0 || mask_at_cleanup != native_mask) return 9;
    return finished == use_entropy ? 0 : 8;
}

int main(void)
{
    char dir[] = "/tmp/solcompat-cancel-XXXXXX", path[100];
    int fail = 0;
    if (!mkdtemp(dir)) return 1;
    snprintf(path, sizeof(path), "%s/egd", dir);
    for (int i = 0; i < 6; ++i) {
        int status;
        use_egd = i >= 2;
        use_entropy = i == 1 || i == 3;
        phase = i == 4 ? connecting : i == 5 ? requesting : reply;
        pid_t child = fork();
        if (!child) _exit(scenario(path));
        if (child < 0 || waitpid(child, &status, 0) != child) return 1;
        unlink(path);
        printf("%s via %s during %s: status %d (exit %d)\n",
               use_entropy ? "getentropy" : "getrandom", use_egd ? "EGD" : "device",
               phase == connecting ? "connect" : phase == requesting ? "request" : "read",
               status, WIFEXITED(status) ? WEXITSTATUS(status) : -1);
        fail |= !WIFEXITED(status) || WEXITSTATUS(status) != 0;
    }
    return rmdir(dir) != 0 || fail;
}
