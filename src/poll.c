/* Masked waits with no descriptors or deadline can use Solaris'
 * atomic sigsuspend. Descriptor and timed waits use poll/select. */
#include <poll.h>
#include <sys/select.h>
#include <signal.h>
#include <time.h>
#include <errno.h>
#include <limits.h>

int
ppoll(struct pollfd *fds, nfds_t nfds,
      const struct timespec *tmo_p, const sigset_t *sigmask)
{
    sigset_t origmask;
    int timeout_ms;
    int ret;

    if (nfds == 0 && !tmo_p && sigmask) return sigsuspend(sigmask);

    if (tmo_p && (tmo_p->tv_sec < 0 || tmo_p->tv_nsec < 0 ||
                  tmo_p->tv_nsec >= 1000000000L)) {
        errno = EINVAL;
        return -1;
    }
    long long remaining = tmo_p ? (long long)tmo_p->tv_sec * 1000 +
        (tmo_p->tv_nsec + 999999L) / 1000000L : -1;

    if (sigmask && sigprocmask(SIG_SETMASK, sigmask, &origmask) < 0)
        return -1;

    do {
        timeout_ms = remaining > INT_MAX ? INT_MAX : (int)remaining;
        ret = poll(fds, nfds, timeout_ms);
        remaining -= timeout_ms;
    } while (ret == 0 && remaining > 0);

    if (sigmask) {
        int saved = errno;
        sigprocmask(SIG_SETMASK, &origmask, NULL);
        errno = saved;
    }

    return ret;
}

int
pselect(int nfds, fd_set *readfds, fd_set *writefds,
        fd_set *exceptfds, const struct timespec *timeout,
        const sigset_t *sigmask)
{
    sigset_t origmask;
    struct timeval tv, *tvp;
    int ret;

    if (nfds == 0 && !timeout && sigmask) return sigsuspend(sigmask);

    if (timeout) {
        if (timeout->tv_sec < 0 || timeout->tv_nsec < 0 ||
            timeout->tv_nsec >= 1000000000L) {
            errno = EINVAL;
            return -1;
        }
        tv.tv_sec = timeout->tv_sec;
        tv.tv_usec = (timeout->tv_nsec + 999L) / 1000L;
        if (tv.tv_usec == 1000000L) {
            if (tv.tv_sec < LONG_MAX) {
                ++tv.tv_sec;
                tv.tv_usec = 0;
            } else {
                tv.tv_usec = 999999;
            }
        }
        tvp = &tv;
    } else {
        tvp = NULL;
    }

    if (sigmask && sigprocmask(SIG_SETMASK, sigmask, &origmask) < 0)
        return -1;

    ret = select(nfds, readfds, writefds, exceptfds, tvp);

    if (sigmask) {
        int saved = errno;
        sigprocmask(SIG_SETMASK, &origmask, NULL);
        errno = saved;
    }

    return ret;
}
