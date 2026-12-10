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
static uintptr_t provider_value;
int solcompat_ssp_random(void *out, size_t size) {
    if (!provider_value || size != sizeof(provider_value)) return -1;
    memcpy(out, &provider_value, size);
    return 0;
}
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
    provider_value = (uintptr_t)0x12345678UL;
    __stack_chk_guard_init();
    if ((uintptr_t)__stack_chk_guard != provider_value) return 1;
    puts("PASS canary provider and high-half mixing");
    return 0;
}
