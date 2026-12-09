/*
 * fenv.c — C99 floating-point environment for Solaris 7 SPARC
 *
 * Solaris 7 has <ieeefp.h> (fpgetround/fpsetround, fpgetsticky/fpsetsticky)
 * but not the C99 <fenv.h> interface. This maps the C99 functions onto
 * the Solaris/SPARC floating-point status register (FSR).
 *
 * SPARC FSR layout (relevant bits):
 *   [4:0]   cexc — current exception flags (sticky after trap)
 *   [9:5]   aexc — accrued exception flags (what we read as "raised")
 *   [31:30] rd   — rounding direction
 *
 * Part of libsolcompat
 */

#include <fenv.h>
#include <float.h>

/* Default environment */
static const fenv_t __fe_dfl_env = 0;
const fenv_t *_fe_dfl_env_p = &__fe_dfl_env;

/*
 * Read/write the SPARC FSR directly via inline assembly.
 * On SPARC v7/v8, the FSR is accessed with st %fsr / ld %fsr.
 */
static unsigned int
read_fsr(void)
{
    unsigned int fsr_value;
    __asm__ __volatile__("st %%fsr, %0" : "=m"(fsr_value));
    return fsr_value;
}

static void
write_fsr(unsigned int fsr_value)
{
    __asm__ __volatile__("ld %0, %%fsr" : : "m"(fsr_value));
}

/* Extract accrued exception bits (FSR[9:5]) */
#define FSR_AEXC(fsr_value) (((fsr_value) >> 5) & 0x1F)

/* Clear specific accrued exception bits */
#define FSR_CLEAR_AEXC(fsr_value, exception_mask) ((fsr_value) & ~(((exception_mask) & 0x1F) << 5))

/* Set specific accrued exception bits */
#define FSR_SET_AEXC(fsr_value, exception_mask) ((fsr_value) | (((exception_mask) & 0x1F) << 5))

/* Extract rounding direction (FSR[31:30]) */
#define FSR_RD(fsr_value) (((fsr_value) >> 30) & 0x3)

/* Set rounding direction */
#define FSR_SET_RD(fsr_value, rounding_direction) (((fsr_value) & ~(0x3U << 30)) | (((unsigned int)(rounding_direction) & 0x3U) << 30))


int
feclearexcept(int exception_flags)
{
    if (exception_flags & ~FE_ALL_EXCEPT)
        return -1;
    unsigned int fsr_value = read_fsr();
    fsr_value = FSR_CLEAR_AEXC(fsr_value, exception_flags);
    /* Also clear current exceptions */
    fsr_value &= ~(exception_flags & 0x1F);
    write_fsr(fsr_value);
    return 0;
}

/* Updating accrued flags cannot trigger an enabled exception. Execute the
 * corresponding SPARC instruction when the caller enabled that trap. */
static void
raise_one(int flag)
{
    unsigned int fsr = read_fsr();
    if (!((fsr >> 23) & flag)) {
        write_fsr(FSR_SET_AEXC(fsr, flag));
        return;
    }

    float numerator = 1.0f, denominator = 0.0f;
    float result;
    switch (flag) {
    case FE_INVALID:
        numerator = 0.0f;
        break;
    case FE_OVERFLOW:
        numerator = FLT_MAX;
        denominator = 0.5f;
        break;
    case FE_UNDERFLOW:
        numerator = FLT_MIN;
        denominator = FLT_MAX;
        break;
    case FE_INEXACT:
        denominator = 3.0f;
        break;
    }
    __asm__ __volatile__("fdivs %1, %2, %0"
                         : "=f"(result) : "f"(numerator), "f"(denominator));
}

int
feraiseexcept(int exception_flags)
{
    if (exception_flags & ~FE_ALL_EXCEPT)
        return -1;
    /* Overflow and underflow precede a separately requested inexact. */
    const int flags[] = {
        FE_INVALID, FE_DIVBYZERO, FE_OVERFLOW, FE_UNDERFLOW, FE_INEXACT
    };
    for (unsigned i = 0; i < sizeof(flags) / sizeof(flags[0]); ++i)
        if (exception_flags & flags[i]) raise_one(flags[i]);
    return 0;
}

int
fetestexcept(int exception_flags)
{
    unsigned int fsr_value = read_fsr();
    return FSR_AEXC(fsr_value) & exception_flags;
}

int
fegetexceptflag(fexcept_t *flag_ptr, int exception_flags)
{
    unsigned int fsr_value = read_fsr();
    *flag_ptr = FSR_AEXC(fsr_value) & exception_flags;
    return 0;
}

int
fesetexceptflag(const fexcept_t *flag_ptr, int exception_flags)
{
    unsigned int fsr_value = read_fsr();
    fsr_value = FSR_CLEAR_AEXC(fsr_value, exception_flags);
    fsr_value = FSR_SET_AEXC(fsr_value, *flag_ptr & exception_flags);
    write_fsr(fsr_value);
    return 0;
}

int
fegetround(void)
{
    unsigned int fsr_value = read_fsr();
    return FSR_RD(fsr_value);
}

int
fesetround(int rounding_direction)
{
    if (rounding_direction < 0 || rounding_direction > 3)
        return -1;
    unsigned int fsr_value = read_fsr();
    fsr_value = FSR_SET_RD(fsr_value, rounding_direction);
    write_fsr(fsr_value);
    return 0;
}

int
fegetenv(fenv_t *env_ptr)
{
    *env_ptr = read_fsr();
    return 0;
}

int
fesetenv(const fenv_t *env_ptr)
{
    if (env_ptr == (const fenv_t *)(-1) /* FE_DFL_ENV */) {
        write_fsr(__fe_dfl_env);
    } else {
        write_fsr(*env_ptr);
    }
    return 0;
}

int
feholdexcept(fenv_t *env_ptr)
{
    *env_ptr = read_fsr();
    /* Clear all exception flags and disable traps */
    unsigned int clean_fsr = *env_ptr;
    clean_fsr = FSR_CLEAR_AEXC(clean_fsr, FE_ALL_EXCEPT);
    clean_fsr &= ~0x1F;           /* clear current exceptions */
    clean_fsr &= ~(0x1F << 23);   /* disable all trap enables */
    write_fsr(clean_fsr);
    return 0;
}

int
feupdateenv(const fenv_t *env_ptr)
{
    /* Save current exceptions, restore env, re-raise saved exceptions */
    unsigned int current_fsr = read_fsr();
    int raised_exceptions = FSR_AEXC(current_fsr);

    fesetenv(env_ptr);

    if (raised_exceptions)
        feraiseexcept(raised_exceptions);

    return 0;
}
