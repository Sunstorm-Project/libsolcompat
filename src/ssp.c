/*
 * ssp.c — Stack Smashing Protector support for Solaris 7
 *
 * Provides __stack_chk_guard (the canary value) and __stack_chk_fail
 * (the handler called when stack corruption is detected).
 *
 * GCC's -fstack-protector-* emits code that checks __stack_chk_guard
 * at function entry/exit. On corruption, __stack_chk_fail is called.
 *
 * Part of libsolcompat — https://github.com/Sunstorm-Project/libsolcompat
 */
#include <stdlib.h>
#include <stdarg.h>   /* before stdio.h: defines __gnuc_va_list */
#include <stdio.h>
#include <unistd.h>
#include <string.h>
#include <time.h>
#include <sys/types.h>

__attribute__((visibility("hidden"))) int solcompat_ssp_random(void *, size_t);

/* The canary value — initialized at load time via constructor */
void *__stack_chk_guard = 0;

/*
 * Mix multiple weak entropy sources into a single canary.
 *
 * The previous fallback wrote a fixed pattern (0x00, 0x00, '\n', 0xff)
 * whenever /dev/urandom was unavailable. On base Solaris 7 without
 * SUNWski, /dev/urandom is always absent — which meant every process
 * linked against libsolcompat shared the SAME guard value across the
 * entire userland. That reduces SSP to a no-op: an attacker who can
 * read libsolcompat can hardcode the guard bytes and trivially bypass
 * -fstack-protector.
 *
 * This fallback mixes gethrtime (high-resolution monotonic time), getpid,
 * time(NULL), and a stack address into a 4-byte canary. This provides
 * weak per-process variation, not cryptographic guessing resistance.
 * SUNWski can provide the kernel random device. prngd provides a separate
 * EGD socket; running it does not create /dev/urandom.
 */
static void
mix_weak_canary_bytes(unsigned char *out)
{
    long long hrt;
    unsigned long mix;
    unsigned char local;

    hrt = gethrtime();
    mix = (unsigned long)hrt;
    mix ^= (unsigned long)((unsigned long long)hrt >> 32);
    mix ^= (unsigned long)getpid() * 2654435761UL;    /* Knuth mul */
    mix ^= (unsigned long)time(NULL) * 16777619UL;    /* FNV prime */
    mix ^= (unsigned long)(uintptr_t)&local;

    out[0] = (unsigned char)(mix >> 0);
    out[1] = (unsigned char)(mix >> 8);
    out[2] = (unsigned char)(mix >> 16);
    out[3] = (unsigned char)(mix >> 24);
    /* Force the low byte to 0 so the canary detects string-overflow
     * NUL-termination attacks (glibc convention); the other 3 bytes
     * carry the per-process variation. */
    out[0] = 0;
}

#if defined(__sun) && defined(__sparc)
#define SSP_INIT_ATTR __attribute__((used, no_stack_protector))
#else
#define SSP_INIT_ATTR __attribute__((constructor, no_stack_protector))
#endif

static void SSP_INIT_ATTR
__stack_chk_guard_init(void)
{
    void *guard;
    if (solcompat_ssp_random(&guard, sizeof(guard)) == 0 && guard != 0) {
        __stack_chk_guard = guard;
        return;
    }
    /* Fallback: per-process weak canary. Better than the fixed
     * 0x00,0x00,'\n',0xff pattern (which was identical across every
     * process and made SSP a no-op). Still not cryptographic. */
    mix_weak_canary_bytes((unsigned char *)&__stack_chk_guard);
}

#if defined(__sun) && defined(__sparc)
/* Solaris 7 rtld invokes DT_INIT but ignores DT_INIT_ARRAY. Keep this
 * initializer in the legacy entry point even when GCC uses .init_array. */
__asm__(".pushsection .init, #alloc, #execinstr\n"
        "call __stack_chk_guard_init\n"
        "nop\n"
        ".popsection");
#endif

void __attribute__((noreturn))
__stack_chk_fail(void)
{
    const char msg[] = "*** stack smashing detected ***: terminated\n";
    write(STDERR_FILENO, msg, sizeof(msg) - 1);
    abort();
}
