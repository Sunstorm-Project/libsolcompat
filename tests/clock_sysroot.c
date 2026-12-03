/* Exercise the installed <time.h> API without explicit solcompat headers.
 * Link native -lrt before libsolcompat: weak aliases must not decide which
 * implementation handles the extended clock IDs advertised by the header.
 * This source must also compile as C++ (including <ctime> first). */
#ifdef __cplusplus
#include <ctime>
#endif
#include <time.h>
#include <stdio.h>
#include <errno.h>
#include <unistd.h>

static int read_clock(clockid_t id, struct timespec *value)
{
    if (clock_gettime(id, value) != 0) {
        perror("clock_gettime");
        return 1;
    }
    if (value->tv_nsec < 0 || value->tv_nsec >= 1000000000L)
        return 1;
    if (clock_getres(id, value) != 0) {
        perror("clock_getres");
        return 1;
    }
    return value->tv_sec < 0 || value->tv_nsec < 0 ||
           value->tv_nsec >= 1000000000L;
}

int main(void)
{
    struct timespec before, after, value;
    if (read_clock(CLOCK_REALTIME, &value) ||
        read_clock(CLOCK_MONOTONIC, &value) ||
        read_clock(CLOCK_PROCESS_CPUTIME_ID, &value) ||
        read_clock(CLOCK_THREAD_CPUTIME_ID, &value))
        return 1;
    if (clock_gettime(CLOCK_MONOTONIC, &before) != 0)
        return 1;
    usleep(20000);
    if (clock_gettime(CLOCK_MONOTONIC, &after) != 0 ||
        after.tv_sec < before.tv_sec ||
        (after.tv_sec == before.tv_sec && after.tv_nsec <= before.tv_nsec))
        return 1;
    errno = 0;
    if (clock_gettime((clockid_t)-1, &value) != -1 || errno != EINVAL)
        return 1;
    errno = 0;
    if (clock_getres((clockid_t)-1, &value) != -1 || errno != EINVAL)
        return 1;
    puts("Installed clock API regression passed");
    return 0;
}
