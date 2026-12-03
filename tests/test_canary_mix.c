/* The upper half of gethrtime must survive mixing on 32-bit SPARC. */
#include <stdint.h>
#define gethrtime audit_hrtime
#define getpid audit_pid
#define time audit_time
#include "../src/ssp.c"
#undef gethrtime
#undef getpid
#undef time
static long long sample;
long long audit_hrtime(void) { return sample; }
pid_t audit_pid(void) { return 0; }
time_t audit_time(time_t *out) { if (out) *out = 0; return 0; }
int main(void) {
    unsigned char a[4], b[4];
    sample = 0x1000000000000LL;
    mix_weak_canary_bytes(a);
    sample = 0x2000000000000LL;
    mix_weak_canary_bytes(b);
    if (a[0] != 0 || b[0] != 0 || !memcmp(a, b, 4)) return 1;
    puts("PASS canary high-half mixing");
    return 0;
}
