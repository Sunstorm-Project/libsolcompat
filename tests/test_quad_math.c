#include <math.h>
#include <fenv.h>
#include <limits.h>
#include <stdio.h>
#include <errno.h>

static int failures;
#define CHECK(expr) do { if (!(expr)) { puts("FAILED " #expr); ++failures; } } while (0)

int main(void)
{
    const long double low = 0x1p-80L, odd = 0x1p60L + 1.0L;
    long double integral;
    int quo;
    CHECK(sqrtl(0x1p2000L) == 0x1p1000L);
    CHECK(sqrtl(0x1p-2000L) == 0x1p-1000L);
    CHECK(sqrtl(1.0L + 2.0L * low) == 1.0L + low);
    CHECK(__builtin_signbit(sqrtl(-0.0L)));
    feclearexcept(FE_ALL_EXCEPT);
    errno = 0;
    CHECK(__builtin_isnan(sqrtl(-1.0L)));
    CHECK(errno == EDOM && fetestexcept(FE_INVALID));
    feclearexcept(FE_ALL_EXCEPT);
    CHECK(__builtin_isnan(sqrtl(__builtin_nanl(""))));
    CHECK(!fetestexcept(FE_INVALID));
    CHECK(truncl(-odd - 0.75L) == -odd);
    CHECK(ceill(1.0L + low) == 2.0L);
    CHECK(floorl(-1.0L - low) == -2.0L);
    CHECK(roundl(0.5L - low) == 0.0L);
    CHECK(modfl(odd + 0.75L, &integral) == 0.75L && integral == odd);
    CHECK(__builtin_signbit(modfl(-odd, &integral)));
    CHECK(fesetround(FE_TONEAREST) == 0);
    feclearexcept(FE_ALL_EXCEPT);
    CHECK(nearbyintl(odd + 0.5L) == odd + 1.0L);
    CHECK(!fetestexcept(FE_INEXACT));
    CHECK(rintl(odd - 0.5L) == odd - 1.0L);
    CHECK(fetestexcept(FE_INEXACT));
    /* Integer square root of 2 * 2^224 gives the lower binary128 neighbor. */
    CHECK(sqrtl(2.0L) == 0x1.6a09e667f3bcc908b2fb1366ea95p0L);
    CHECK(fesetround(FE_DOWNWARD) == 0);
    CHECK(sqrtl(2.0L) == 0x1.6a09e667f3bcc908b2fb1366ea95p0L);
    CHECK(nearbyintl(-1.0L - low) == -2.0L);
    CHECK(fesetround(FE_UPWARD) == 0);
    CHECK(sqrtl(2.0L) == 0x1.6a09e667f3bcc908b2fb1366ea96p0L);
    CHECK(nearbyintl(1.0L + low) == 2.0L);
    CHECK(fesetround(FE_TOWARDZERO) == 0);
    CHECK(nearbyintl(-odd - 0.75L) == -odd);
    CHECK(fesetround(FE_TONEAREST) == 0);
    CHECK(llrintl(odd) == (1LL << 60) + 1);
    CHECK(llroundl(odd + 0.5L) == (1LL << 60) + 2);
    CHECK(lroundl(0.5L - low) == 0);
    CHECK(lrintl(1.5L - low) == 1);
    feclearexcept(FE_ALL_EXCEPT);
    (void)llroundl(0x1p63L);
    CHECK(fetestexcept(FE_INVALID));
    CHECK(fminl(odd, odd + 1) == odd);
    CHECK(fmaxl(1.0L, 1.0L + low) == 1.0L + low);
    CHECK(__builtin_signbit(fminl(-0.0L, 0.0L)));
    CHECK(!__builtin_signbit(fmaxl(0.0L, -0.0L)));
    CHECK(fdiml(1.0L + low, 1.0L) == low);
    CHECK(logbl(0x1p2000L) == 2000.0L);
    feclearexcept(FE_ALL_EXCEPT);
    CHECK(__builtin_isnan(nanl("")));
    CHECK(!fetestexcept(FE_INVALID));
    CHECK(fmodl(0x1p2000L, 3.0L) == 1.0L);
    CHECK(fmodl(2.0L + low, 1.0L + low) == 1.0L);
    CHECK(fmodl(1.0L, 0x1p-16494L) == 0.0L);
    CHECK(__builtin_signbit(fmodl(-4.0L, 2.0L)));
    CHECK(remquol(2.0L + low, 1.0L + low, &quo) == -low && (quo & 7) == 2);
    CHECK(remquol(-7.0L, 2.0L, &quo) == 1.0L && quo == -4);
    CHECK(remquol(5.0L, -2.0L, &quo) == 1.0L && quo == -2);
    CHECK(remquol(0x1p2000L, 3.0L, &quo) == 1.0L && (quo & 7) == 5);
    CHECK(remainderl(3.0L * 0x1p-16494L, 2.0L * 0x1p-16494L) == -0x1p-16494L);
    CHECK(remainderl(1.0L, __builtin_infl()) == 1.0L);
    feclearexcept(FE_ALL_EXCEPT);
    CHECK(__builtin_isnan(remainderl(1.0L, 0.0L)) && fetestexcept(FE_INVALID));
    return failures != 0;
}
