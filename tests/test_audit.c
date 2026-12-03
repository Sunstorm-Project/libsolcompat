/* Edge contracts missed by test_all. Each case runs in a child so a crash
 * is reported without losing the other results. Target: Solaris 7/SPARC. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <time.h>
#include <poll.h>
#include <sys/select.h>
#include <sys/wait.h>
#include <unistd.h>
#include <solcompat/string_ext.h>
#include <solcompat/stdio_ext.h>
#include <solcompat/clock.h>
#include <solcompat/poll_ext.h>
#include <solcompat/math_ext.h>

static int string_end(void) {
    char b[8];
    if (stpncpy(b, "ab", sizeof b) != b + 2 || memcmp(b, "ab\0\0\0\0\0\0", 8)) return 1;
    return stpncpy(b, "abcdefghij", 8) != b + 8 || stpncpy(b, "", 0) != b;
}
static int poll_invalid(void) {
    struct timespec t = {0, -1};
    errno = 0;
    if (ppoll(NULL, 0, &t, NULL) != -1 || errno != EINVAL) return 1;
    t.tv_nsec = 1000000000L;
    errno = 0;
    return ppoll(NULL, 0, &t, NULL) != -1 || errno != EINVAL;
}
static int select_invalid(void) {
    struct timespec t = {0, -1};
    errno = 0;
    return pselect(0, NULL, NULL, NULL, &t, NULL) != -1 || errno != EINVAL;
}
static int sleep_invalid(void) {
    struct timespec t = {0, 0};
    if (clock_nanosleep((clockid_t)-1, 0, &t, NULL) != EINVAL) return 1;
    t.tv_nsec = -1;
    if (clock_nanosleep(CLOCK_MONOTONIC, 0, &t, NULL) != EINVAL) return 1;
    t.tv_nsec = 1000000000L;
    if (clock_nanosleep(CLOCK_MONOTONIC, 0, &t, NULL) != EINVAL) return 1;
    t.tv_nsec = 0;
    if (clock_nanosleep(CLOCK_THREAD_CPUTIME_ID, 0, &t, NULL) != EINVAL) return 1;
    if (clock_nanosleep(CLOCK_PROCESS_CPUTIME_ID, 0, &t, NULL) != ENOTSUP) return 1;
    errno = EDOM;
    return clock_nanosleep(CLOCK_MONOTONIC, 0, &t, NULL) != 0 || errno != EDOM;
}
static int sleep_absolute(void) {
    struct timespec t = {0, 0}, remain = {123, 456};
    if (clock_gettime(CLOCK_MONOTONIC, &t)) return 1;
    t.tv_sec++;
    if (clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &t, &remain)) return 1;
    if (remain.tv_sec != 123 || remain.tv_nsec != 456) return 1;
    return 0;
}
static int memread(void) {
    char b[] = "abc";
    FILE *f = fmemopen(b, 3, "r");
    if (!f || fgetc(f) != 'a' || fgetc(f) != 'b' || fgetc(f) != 'c' || fflush(f)) return 1;
    return fclose(f) != 0;
}
static int memappend(void) {
    char b[16] = "abc";
    FILE *f = fmemopen(b, sizeof b, "a");
    if (!f || fputs("def", f) < 0 || fclose(f)) return 1;
    return strcmp(b, "abcdef") != 0;
}
static int math_round(void) {
    volatile double x = 4503599627370497.0, z = -0.0;
    return round(x) != x || !__builtin_signbit(round(z)) ||
           round(0x1.fffffffffffffp-2) != 0.0 || round(-0.5) != -1.0;
}
static int math_nan(void) {
    volatile double n = __builtin_nan("");
    return !__builtin_isnan(fdim(n, 1.0));
}
static int math_quotient(void) {
    int q, x;
    for (x = -63; x <= 63; ++x) {
        int nearest = x / 2;
        int bits;
        double r;
        if ((x % 2) && (nearest % 2)) nearest += x > 0 ? 1 : -1;
        bits = nearest < 0 ? -((-nearest) & 7) : nearest & 7;
        r = remquo((double)x, 2.0, &q);
        if (r != x - nearest * 2 || q != bits) return 1;
    }
    if (remquo(0x1p100, 3.0, &q) != 1.0 || q != 5) return 1;
    if (remquo(1.0, 0x1p-1074, &q) != 0.0 || q != 0) return 1;
    return 0;
}
static int math_float_class(void) {
    volatile float subnormal = 0x1p-149f;
    return solcompat_fpclassify_f(subnormal) != FP_SUBNORMAL;
}
int main(void) {
    static const struct { const char *name; int (*fn)(void); } cases[] = {
        {"round large integer and signed zero", math_round},
        {"fdim NaN propagation", math_nan}, {"remquo negative quotient", math_quotient},
        {"float subnormal classification", math_float_class},
        {"stpncpy end pointer", string_end}, {"ppoll invalid timespec", poll_invalid},
        {"pselect invalid timespec", select_invalid}, {"clock_nanosleep invalid clock", sleep_invalid},
        {"absolute sleep preserves remain", sleep_absolute},
        {"fflush read-only fmemopen", memread}, {"fmemopen append preserves prefix", memappend}
    };
    unsigned i; int failures = 0;
    for (i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        int status; pid_t p;
        fflush(stdout);
        p = fork();
        if (p == 0) _exit(cases[i].fn());
        if (p < 0 || waitpid(p, &status, 0) != p) return 2;
        if (!WIFEXITED(status) || WEXITSTATUS(status)) {
            printf("FAIL %s (status %d)\n", cases[i].name, status); ++failures;
        } else printf("PASS %s\n", cases[i].name);
    }
    return failures != 0;
}
