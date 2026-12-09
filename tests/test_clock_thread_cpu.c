#include <time.h>
#include <sys/time.h>
#include <sys/lwp.h>
#include <thread.h>
#include <stdio.h>
#include <errno.h>
#include <unistd.h>

static long long ns(const struct timespec *t)
{
    return (long long)t->tv_sec * 1000000000LL + t->tv_nsec;
}

static long long native_cpu(void)
{
    struct lwpinfo info;
    if (_lwp_info(&info) < 0) return -1;
    return ns(&info.lwp_utime) + ns(&info.lwp_stime);
}

static void *busy(void *arg)
{
    long long start = native_cpu(), now;
    if (start < 0) return arg;
    do {
        for (volatile int i = 0; i < 10000; ++i) {}
        now = native_cpu();
        if (now < 0) return arg;
    } while (now - start < 200000000LL);
    return NULL;
}

static void *bound(void *arg)
{
    struct timespec cpu, process, res;
    struct itimerval timer = {{120, 0}, {600, 0}}, old, current;
    if (setitimer(ITIMER_VIRTUAL, &timer, &old)) return arg;
    long long low = native_cpu();
    int rc = clock_gettime(CLOCK_THREAD_CPUTIME_ID, &cpu);
    long long high = native_cpu();
    int bad = rc || low < 0 || high < low || ns(&cpu) < low || ns(&cpu) > high ||
        clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &process) ||
        ns(&process) <= high || clock_getres(CLOCK_THREAD_CPUTIME_ID, &res) ||
        ns(&res) != 999999999L / sysconf(_SC_CLK_TCK) + 1 ||
        clock_getres(CLOCK_THREAD_CPUTIME_ID, NULL);
    if (getitimer(ITIMER_VIRTUAL, &current) || current.it_value.tv_sec < 590 ||
        current.it_interval.tv_sec != 120) bad = 1;
    if (setitimer(ITIMER_VIRTUAL, &old, NULL)) bad = 1;
    return bad ? arg : NULL;
}

static void *unbound(void *arg)
{
    struct timespec cpu;
    errno = 0;
    if (clock_gettime(CLOCK_THREAD_CPUTIME_ID, &cpu) != -1 || errno != ENOTSUP)
        return arg;
    errno = 0;
    if (clock_getres(CLOCK_THREAD_CPUTIME_ID, NULL) != -1 || errno != ENOTSUP)
        return arg;
    return NULL;
}

static int run(void *(*fn)(void *), long flags)
{
    thread_t t;
    int failure;
    void *result;
    return thr_create(NULL, 0, fn, &failure, flags, &t) ||
        thr_join(t, NULL, &result) || result != NULL;
}

int main(void)
{
    int bad = 0;
    if (run(busy, THR_BOUND)) return 1;
    if (run(bound, THR_BOUND)) { puts("Bound clock or timer mismatch"); bad = 1; }
    if (run(unbound, 0)) { puts("Unbound thread clock mismatch"); bad = 1; }
    if (!bad) puts("Bound thread CPU time, resolution and timer preservation passed");
    return bad;
}
