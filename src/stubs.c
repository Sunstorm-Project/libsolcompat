/* Additional Solaris 7 threading and process interfaces. */
#include <stdlib.h>
#include <string.h>
#include <locale.h>
#include <errno.h>
#include <poll.h>     /* poll(NULL, 0, ms) — nanosleep-free sleep for sem_timedwait */
#include <pthread.h>
#include <time.h>
#include <sys/types.h>

extern int solcompat_clock_gettime(clockid_t, struct timespec *);

#ifndef HAVE_PTHREAD_SETNAME_NP
int
pthread_setname_np(pthread_t thread, const char *name)
{
    /* Solaris 7 has no thread naming API — silently succeed */
    (void)thread;
    (void)name;
    return 0;
}
#endif

int
pthread_getname_np(pthread_t thread, char *name, size_t len)
{
    /* Solaris 7 has no thread naming API — return empty string */
    (void)thread;
    if (len > 0)
        name[0] = '\0';
    return 0;
}

/*
 * sem_timedwait — wait on a semaphore with a timeout.
 *
 * Solaris 7 has sem_wait() and sem_trywait() (POSIX.1b real-time) but
 * not sem_timedwait() (POSIX.1-2001).  We emulate by polling sem_trywait()
 * with bounded poll() intervals.
 *
 * This is not efficient for long waits, but Python's usage is primarily
 * for thread synchronization with short timeouts.  For the single-CPU
 * QEMU target, the polling approach is acceptable.
 */
#include <semaphore.h>
#include <time.h>
#include <sys/time.h>

#ifndef HAVE_SEM_TIMEDWAIT
int
sem_timedwait(sem_t *sem, const struct timespec *abs_timeout)
{
    struct timeval now;

    for (;;) {
        /* Try to acquire immediately */
        if (sem_trywait(sem) == 0)
            return 0;

        if (errno != EAGAIN)
            return -1; /* Real error, not just "would block" */

        /* POSIX permits immediate acquisition without inspecting the deadline. */
        if (abs_timeout->tv_nsec < 0 || abs_timeout->tv_nsec >= 1000000000L) {
            errno = EINVAL;
            return -1;
        }
        if (gettimeofday(&now, NULL) < 0)
            return -1;
        long long remaining = ((long long)abs_timeout->tv_sec - now.tv_sec) *
            1000000000LL + abs_timeout->tv_nsec - now.tv_usec * 1000L;
        if (remaining <= 0) {
            errno = ETIMEDOUT;
            return -1;
        }
        int delay = remaining >= 10000000 ? 10 : (int)((remaining + 999999) / 1000000);
        if (poll(NULL, 0, delay) < 0)
            return -1;
    }
}
#endif /* HAVE_SEM_TIMEDWAIT */

/* ================================================================
 * Additional POSIX.1-2024 stubs
 * ================================================================ */

#include <sys/types.h>
#include <unistd.h>
#include <stropts.h>      /* ioctl() on Solaris 7 */
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/sockio.h>   /* SIOCATMARK on Solaris */

/* Solaris 7 declares ioctl in <unistd.h> and <stropts.h> but only when
   __EXTENSIONS__ is defined. GCC 15 cross-compile may not have it —
   provide a fallback declaration. */
extern int ioctl(int, int, ...);

#include <langinfo.h>

/*
 * sockatmark — test whether socket is at out-of-band mark.
 * POSIX.1-2001. Solaris 7 has the ioctl but not the function wrapper.
 */
int
sockatmark(int socket_fd)
{
    int at_mark = 0;
    if (ioctl(socket_fd, SIOCATMARK, &at_mark) < 0)
        return -1;
    return at_mark != 0;
}

/*
 * posix_madvise — memory advisory (no-op on Solaris 7).
 * POSIX.1-2001. Solaris 7 has madvise() but not the POSIX variant.
 * The POSIX version cannot fail with EAGAIN, so a no-op is compliant.
 */
int
posix_madvise(void *address, size_t length, int advice)
{
    (void)address;
    (void)length;
    (void)advice;
    return 0;
}

/*
 * pthread_condattr_getclock / setclock — condition variable clock selection.
 * POSIX.1-2001. Solaris 7 pthreads don't support clock selection.
 * Only CLOCK_REALTIME requests succeed; all other clocks are rejected.
 */
#ifndef HAVE_PTHREAD_CONDATTR_GETCLOCK
int
pthread_condattr_getclock(const pthread_condattr_t *restrict attribute,
                          int *restrict clock_id)
{
    (void)attribute;
    *clock_id = 0; /* CLOCK_REALTIME */
    return 0;
}

int
pthread_condattr_setclock(pthread_condattr_t *attribute, int clock_id)
{
    /* Solaris 7 timed waits use realtime. Reject unsupported clocks so
     * a consumer can select a fallback rather than use the wrong epoch. */
    (void)attribute;
    return clock_id == 0 ? 0 : EINVAL;
}
#endif

/*
 * solcompat_pthread_cond_timedwait_monotonic — monotonic-timeout variant
 * of pthread_cond_timedwait for callers that set CLOCK_MONOTONIC on the
 * condattr. Translates the monotonic abs_timeout into the equivalent
 * realtime abs_timeout at call time, then calls pthread_cond_timedwait.
 *
 * Accuracy: a wall-clock jump (ntpdate, date(1)) occurring inside the
 * actual wait window distorts the timeout by the size of the jump —
 * same failure mode as a native CLOCK_REALTIME wait. The wrapper
 * doesn't fix that, but it narrows the window from "for the entire
 * wait" to "from translation to the first kernel wakeup".
 *
 * Declared in include/solcompat/stubs.h alongside the other pthread
 * stubs; consumers that need monotonic semantics opt into this call
 * explicitly.
 */
int
solcompat_pthread_cond_timedwait_monotonic(pthread_cond_t *restrict cond,
                                           pthread_mutex_t *restrict mutex,
                                           const struct timespec *restrict abs_monotonic_timeout)
{
    struct timespec now_realtime, now_monotonic, abs_realtime;
    long long delta_sec;
    long delta_nsec;

    if (!abs_monotonic_timeout || abs_monotonic_timeout->tv_nsec < 0 ||
        abs_monotonic_timeout->tv_nsec >= 1000000000L)
        return EINVAL;

    /* Snap both clocks as close together as possible so the translation
     * is based on the smallest window of clock skew. clock_gettime itself
     * is provided by libsolcompat src/clock.c. */
    if (solcompat_clock_gettime(0, &now_realtime) != 0)
        return errno;
    if (solcompat_clock_gettime(4, &now_monotonic) != 0)
        return errno;

    /* delta = abs_monotonic_timeout - now_monotonic (signed nanoseconds) */
    delta_sec = (long long)abs_monotonic_timeout->tv_sec - (long long)now_monotonic.tv_sec;
    delta_nsec = abs_monotonic_timeout->tv_nsec - now_monotonic.tv_nsec;
    if (delta_nsec < 0) {
        delta_nsec += 1000000000L;
        delta_sec  -= 1;
    }

    /* abs_realtime = now_realtime + delta */
    abs_realtime.tv_sec = now_realtime.tv_sec + (time_t)delta_sec;
    abs_realtime.tv_nsec = now_realtime.tv_nsec + delta_nsec;
    if (abs_realtime.tv_nsec >= 1000000000L) {
        abs_realtime.tv_nsec -= 1000000000L;
        abs_realtime.tv_sec  += 1;
    }

    return pthread_cond_timedwait(cond, mutex, &abs_realtime);
}

/*
 * pthread_attr_getstack / setstack — thread stack attributes.
 * POSIX.1-2001. Solaris 7 has setstacksize/getstacksize but not
 * the combined stack address + size variants.
 */
#ifndef HAVE_PTHREAD_ATTR_GETSTACK
int
pthread_attr_getstack(const pthread_attr_t *restrict attribute,
                      void **restrict stack_address,
                      size_t *restrict stack_size)
{
    /* Combined stack-address emulation is not implemented. Do not
     * manufacture a successful address/size result. */
    (void)attribute; (void)stack_address; (void)stack_size;
    return ENOTSUP;
}

int
pthread_attr_setstack(pthread_attr_t *attribute,
                      void *stack_address, size_t stack_size)
{
    (void)attribute; (void)stack_address; (void)stack_size;
    return ENOTSUP;
}
#endif

/*
 * mq_timedreceive / mq_timedsend — timed message queue operations.
 * POSIX.1-2001. Solaris 7 has basic mqueue but not timed variants.
 * Return ENOSYS rather than falling back to the blocking non-timed
 * versions (which would silently ignore the contract and could deadlock).
 *
 * Not calling mq_receive/mq_send keeps these .o files free of librt-
 * versioned symbols (mq_* live in librt on Solaris 7), which matters
 * for consumers of libsolcompat.a that don't link -lrt — the archive
 * member otherwise pulls mq_send@@SUNW_* into their link.
 */
#include <mqueue.h>

ssize_t
mq_timedreceive(mqd_t queue_descriptor, char *message_buffer,
                 size_t message_length, unsigned int *message_priority,
                 const struct timespec *abs_timeout)
{
    (void)queue_descriptor; (void)message_buffer; (void)message_length;
    (void)message_priority; (void)abs_timeout;
    errno = ENOSYS;
    return (ssize_t)-1;
}

int
mq_timedsend(mqd_t queue_descriptor, const char *message_buffer,
              size_t message_length, unsigned int message_priority,
              const struct timespec *abs_timeout)
{
    (void)queue_descriptor; (void)message_buffer; (void)message_length;
    (void)message_priority; (void)abs_timeout;
    errno = ENOSYS;
    return -1;
}
