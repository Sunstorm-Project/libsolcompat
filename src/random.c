/* Solaris 7 randomness from kernel devices or an explicitly configured EGD socket.
 * Secure APIs never synthesize entropy unless the explicit development-only
 * SOLCOMPAT_ALLOW_WEAK_RANDOM=1 option is set. */
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <time.h>
#include <limits.h>
#include <signal.h>
#include <pthread.h>
#include <poll.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/syscall.h>
/* Bootstrap may precede installation of the sysroot overlay. */
#include "../sysroot-overlay/usr/include/sys/random.h"
extern long long gethrtime(void);
/* Solaris POSIX sigwait entry point (the default sigwait has a one-argument
 * ABI). Its libc wrapper dispatches through libpthread when present. */
extern int __posix_sigwait(const sigset_t *, int *);
extern char *secure_getenv(const char *);
#define EGD_MAX_REQUEST 255

/* The native pthread cleanup macros require _getfp from libthread.
 * Programs using only libc run the same release path on normal return. */
#pragma weak _getfp

static void release_provider(void *argument)
{
    int *owned_fd = argument;
    int saved_errno = errno;
    if (*owned_fd >= 0) {
        int old_state = PTHREAD_CANCEL_ENABLE;
        if (_getfp) pthread_setcancelstate(PTHREAD_CANCEL_DISABLE, &old_state);
        close(*owned_fd);
        *owned_fd = -1;
        if (_getfp) pthread_setcancelstate(old_state, NULL);
    }
    errno = saved_errno;
}

/* Solaris 7 lacks MSG_NOSIGNAL. Block SIGPIPE only for this calling thread
 * and LWP while writing the request; consume only a newly generated signal.
 * Do not install a process-global signal handler or disturb a pending signal.
 * Native mask capture also handles libc's no-op pthread_sigmask stub. */
static int egd_write_request(int fd, const unsigned char request[2])
{
    sigset_t pipe_set, kernel_mask, thread_mask, pending;
    size_t sent = 0;
    int error = 0, had_pending;
    if (syscall(SYS_sigprocmask, SIG_SETMASK, NULL, &kernel_mask) < 0) return -1;
    thread_mask = kernel_mask;
    if ((error = pthread_sigmask(SIG_SETMASK, NULL, &thread_mask)) != 0) { errno = error; return -1; }
    sigemptyset(&pipe_set); sigaddset(&pipe_set, SIGPIPE);
    if ((error = pthread_sigmask(SIG_BLOCK, &pipe_set, NULL)) != 0) { errno = error; return -1; }
    if (syscall(SYS_sigprocmask, SIG_BLOCK, &pipe_set, NULL) < 0) { error = errno; goto restore; }
    if (sigpending(&pending) < 0) { error = errno; goto restore; }
    had_pending = sigismember(&pending, SIGPIPE) == 1;
    while (sent < 2) {
        ssize_t n = write(fd, request + sent, 2 - sent);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) { error = n < 0 ? errno : EIO; break; }
        sent += (size_t)n;
    }
    if (error == EPIPE && !had_pending) {
        int received, rc;
        /* The failed write generated SIGPIPE synchronously. Solaris libpthread
         * may retain it in user-thread state, beyond the native timed wait. */
        if (sigpending(&pending) == 0 && sigismember(&pending, SIGPIPE) == 1) {
            do { rc = __posix_sigwait(&pipe_set, &received); }
            while (rc == EINTR);
        }
    }
restore:
    /* Solaris libthread supplies its own signal mask while unwinding a
     * cancelled thread. Restore the caller mask only on normal return. */
    pthread_sigmask(SIG_SETMASK, &thread_mask, NULL);
    syscall(SYS_sigprocmask, SIG_SETMASK, &kernel_mask, NULL);
    if (error) { errno = error; return -1; }
    return 0;
}
static int egd_wait(int fd, short events, long long deadline)
{
    struct pollfd ready = { fd, events, 0 };
    long long remaining = deadline - gethrtime();
    int result;
    if (remaining <= 0) { errno = EAGAIN; return -1; }
    result = poll(&ready, 1, (int)((remaining + 999999) / 1000000));
    if (result > 0) return 0;
    if (result == 0) errno = EAGAIN;
    return -1;
}

static int egd_connect(int *owned_fd, int nonblock, long long deadline)
{
    const char *path = deadline ? NULL : secure_getenv("SOLCOMPAT_EGD_SOCKET");
    struct sockaddr_un address;
    int fd, error, bits;
    if (!path || !*path) { errno = ENOENT; return -1; }
    if (strlen(path) >= sizeof(address.sun_path)) { errno = ENAMETOOLONG; return -1; }
    fd = socket(AF_UNIX, SOCK_STREAM, 0);
    *owned_fd = fd;
    if (fd < 0) return -1;
    if (fcntl(fd, F_SETFD, FD_CLOEXEC) < 0) goto fail;
    if (nonblock) {
        bits = fcntl(fd, F_GETFL);
        if (bits < 0 || fcntl(fd, F_SETFL, bits | O_NONBLOCK) < 0) goto fail;
    }
    memset(&address, 0, sizeof address); address.sun_family = AF_UNIX;
    strcpy(address.sun_path, path);
    if (connect(fd, (struct sockaddr *)&address, sizeof address) < 0) {
        socklen_t size = sizeof error;
        if (!deadline || (errno != EINPROGRESS && errno != EWOULDBLOCK)) goto fail;
        if (egd_wait(fd, POLLOUT, deadline) < 0) goto fail;
        if (getsockopt(fd, SOL_SOCKET, SO_ERROR, &error, &size) < 0) goto fail;
        if (error) { errno = error; goto fail; }
    }
    return fd;
fail:
    error = errno;
    if (nonblock && (error == EINPROGRESS || error == EWOULDBLOCK)) error = EAGAIN;
    errno = error; return -1;
}
/* A startup request may wait briefly for a reply to command 1. The
 * socket stays nonblocking and the same deadline covers the whole reply. */
static ssize_t egd_read_reply(int fd, void *buf, size_t length, long long deadline)
{
    if (deadline && egd_wait(fd, POLLIN, deadline) < 0) return -1;
    return read(fd, buf, length);
}

static ssize_t egd_read(int *owned_fd, void *buf, size_t length, unsigned flags, int startup)
{
    int nonblock = !!(flags & GRND_NONBLOCK), error = 0;
    long long deadline = startup ? gethrtime() + 100000000LL : 0;
    int fd = egd_connect(owned_fd, nonblock, deadline);
    unsigned char *out = buf;
    size_t total = 0;
    if (fd < 0) return -1;
    while (total < length) {
        size_t chunk = length - total, got = 0;
        unsigned char request[2], available;
        if (chunk > EGD_MAX_REQUEST) chunk = EGD_MAX_REQUEST;
        request[0] = nonblock ? 1 : 2; request[1] = (unsigned char)chunk;
        if (egd_write_request(fd, request) < 0) { error = errno; break; }
        if (nonblock) {
            ssize_t n;
            do { n = egd_read_reply(fd, &available, 1, deadline); } while (n < 0 && errno == EINTR);
            if (n != 1) { error = n < 0 ? errno : EIO; break; }
            if (available > chunk) { error = EIO; break; }
            if (!available) { error = EAGAIN; break; }
            chunk = available;
        }
        while (got < chunk) {
            ssize_t n = egd_read_reply(fd, out + total, chunk - got, deadline);
            if (n < 0 && errno == EINTR && length <= 256) continue;
            if (n <= 0) { error = n < 0 ? errno : EIO; break; }
            got += (size_t)n; total += (size_t)n;
        }
        /* Nonblocking mode returns the available reply, never waits for
         * another request or reconnects to fill the original length. */
        if (error || nonblock) break;
    }
    if (total) return (ssize_t)total;
    errno = error ? error : EIO; return -1;
}
static ssize_t read_from_provider(int *owned_fd, void *buf, size_t length, unsigned flags, int startup)
{
    int fd, error, open_flags = O_RDONLY;
    ssize_t n;
    if (flags & GRND_NONBLOCK) open_flags |= O_NONBLOCK;
    fd = open(flags & GRND_RANDOM ? "/dev/random" : "/dev/urandom", open_flags);
    if (fd < 0 && errno == EINTR) return -1;
    if (fd < 0 && (errno == ENOENT || errno == ENODEV || errno == ENXIO) && !(flags & GRND_RANDOM)) fd = open("/dev/random", open_flags);
    if (fd < 0 && errno == EINTR) return -1;
    if (fd >= 0) {
        *owned_fd = fd;
        if (fcntl(fd, F_SETFD, FD_CLOEXEC) < 0) return -1;
        do { n = read(fd, buf, length); }
        while (n < 0 && errno == EINTR && length <= 256 && !(flags & GRND_RANDOM));
        error = n == 0 ? EIO : errno;
        release_provider(owned_fd);
        if (n > 0) return n;
        errno = error;
        if (error == EFAULT || error == EINTR || error == EAGAIN || (flags & GRND_RANDOM)) return -1;
    }
    if (flags & GRND_RANDOM) {
        if (errno == ENOENT || errno == ENODEV || errno == ENXIO) errno = ENOTSUP;
        return -1;
    }
    if (startup || (errno != ENOENT && errno != ENODEV && errno != ENXIO)) return -1;
    return egd_read(owned_fd, buf, length, flags, startup);
}

static ssize_t provider_read(void *buf, size_t length, unsigned flags)
{
    int owned_fd = -1;
    ssize_t result;
    if (_getfp) {
        pthread_cleanup_push(release_provider, &owned_fd);
        result = read_from_provider(&owned_fd, buf, length, flags, 0);
        pthread_cleanup_pop(0);
    } else {
        result = read_from_provider(&owned_fd, buf, length, flags, 0);
    }
    release_provider(&owned_fd);
    return result;
}
/* Used by the stack guard constructor. Ignore the public random API's
 * environment overrides and never wait for the daemon to gather entropy. */
__attribute__((visibility("hidden")))
int solcompat_ssp_random(void *buf, size_t length)
{
    int owned_fd = -1;
    ssize_t result = read_from_provider(&owned_fd, buf, length, GRND_NONBLOCK, 1);
    release_provider(&owned_fd);
    return result == (ssize_t)length ? 0 : -1;
}

static int get_random_bytes(void *buf, size_t length)
{
    size_t done = 0;
    while (done < length) {
        ssize_t n = provider_read((char *)buf + done, length - done, 0);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return -1;
        done += (size_t)n;
    }
    return 0;
}
void explicit_bzero(void *s, size_t n)
{
    volatile unsigned char *p = s;
    while (n--) *p++ = 0;
}

static int
allow_weak_random(void)
{
    const char *value = secure_getenv("SOLCOMPAT_ALLOW_WEAK_RANDOM");
    return value != NULL && strcmp(value, "1") == 0;
}

/*
 * Fallback PRNG seeded from system state.
 * NOT cryptographically secure — only used when /dev/random
 * is unavailable.
 */
static void
fallback_random_bytes(void *buf, size_t len)
{
    unsigned char *p = (unsigned char *)buf;
    unsigned long state;
    long long hr = gethrtime();
    size_t i;
    state = (unsigned long)hr ^ (unsigned long)((unsigned long long)hr >> 32) ^
            (unsigned long)getpid() ^ (unsigned long)time(NULL) ^ (unsigned long)(size_t)&state;

    for (i = 0; i < len; i++) {
        /* Simple LCG — not crypto grade */
        state = state * 1103515245UL + 12345UL;
        p[i] = (unsigned char)(state >> 16);
    }
}

int
getentropy(void *buffer, size_t length)
{
    if (length > 256) {
        errno = EIO;
        return -1;
    }

    if (length && buffer == NULL) { errno = EFAULT; return -1; }
    /* getentropy has no deferred cancellation point, including while it
     * waits for an EGD reply. getrandom retains cancellable provider I/O. */
    int old_state = PTHREAD_CANCEL_ENABLE;
    if (_getfp) pthread_setcancelstate(PTHREAD_CANCEL_DISABLE, &old_state);
    int result = get_random_bytes(buffer, length);
    int error = errno;
    if (_getfp) pthread_setcancelstate(old_state, NULL);
    errno = error;
    if (result == 0) return 0;

    /*
     * No /dev/random or /dev/urandom available.
     *
     * Silently falling back to the LCG was a cryptographic footgun:
     * OpenSSL / OpenSSH / Python's `secrets` / any caller of
     * arc4random() seeds from getentropy(); if this function silently
     * returns LCG output, session keys / nonces / CSRF tokens become
     * predictable with zero diagnostic.  A loud failure is strictly
     * better than a silent weak-entropy substitution.
     *
     * If a caller explicitly wants the predictable fallback (e.g. for
     * testing), they can set SOLCOMPAT_ALLOW_WEAK_RANDOM=1.
     *
     * Base Solaris 7 without SUNWski has neither /dev/random nor
     * /dev/urandom, so this path is hit by default on vanilla installs.
     * The right remediation is to install SSTrand;
     * libsolcompat refuses to paper over its absence with an LCG.
     */
    if (errno == EFAULT) return -1;
    if (allow_weak_random()) {
        fallback_random_bytes(buffer, length);
        return 0;
    }
    errno = EIO;
    return -1;
}

/* getrandom emulation with Linux flag validation and partial results. EGD nonblocking
 * requests use command 1 with nonblocking transport, not just its no-entropy-
 * wait protocol. GRND_RANDOM requires the native random device. INSECURE is
 * accepted but still uses a secure provider; it does not enable weak output. */
ssize_t
getrandom(void *buf, size_t buflen, unsigned int flags)
{
    ssize_t result;
    if ((flags & ~(GRND_NONBLOCK | GRND_RANDOM | GRND_INSECURE)) ||
        ((flags & GRND_RANDOM) && (flags & GRND_INSECURE))) { errno = EINVAL; return -1; }
    if (!buflen) return 0;
    if (!buf) { errno = EFAULT; return -1; }
    if (buflen > ((size_t)-1 >> 1)) buflen = (size_t)-1 >> 1;
    /* INSECURE may relax entropy readiness, never request a new wait.
     * We still require provider bytes, but use nonblocking transport. */
    result = provider_read(buf, buflen, flags | ((flags & GRND_INSECURE) ? GRND_NONBLOCK : 0));
    if (result >= 0) return result;
    if (errno == EINTR || errno == EAGAIN || errno == EFAULT || errno == ENOTSUP) return -1;
    if (allow_weak_random() && !(flags & GRND_RANDOM)) {
        fallback_random_bytes(buf, buflen); return (ssize_t)buflen;
    }
    errno = EIO; return -1;
}

/* arc4random has no error return. Consume provider bytes directly instead
 * of expanding a seed with an unreviewed, non-cryptographic mixer. If no
 * provider is available, terminate rather than return uninitialized data.
 * getentropy limits requests to 256 bytes; chunk larger buffers. */
void
arc4random_buf(void *buf, size_t nbytes)
{
    unsigned char *p = (unsigned char *)buf;
    while (nbytes != 0) {
        size_t chunk = nbytes > 256 ? 256 : nbytes;
        if (getentropy(p, chunk) != 0)
            abort();
        p += chunk;
        nbytes -= chunk;
    }
}

uint32_t
arc4random(void)
{
    uint32_t value;
    arc4random_buf(&value, sizeof(value));
    return value;
}

uint32_t
arc4random_uniform(uint32_t upper_bound)
{
    uint32_t min, r;

    if (upper_bound < 2)
        return 0;

    /* Avoid modulo bias */
    min = (uint32_t)(0U - upper_bound) % upper_bound;
    for (;;) {
        r = arc4random();
        if (r >= min)
            return r % upper_bound;
    }
}
