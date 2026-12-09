#include <math.h>
#include <fenv.h>
#include <float.h>
#include <errno.h>
#include <stdio.h>

enum precision { BINARY32, BINARY64, BINARY128 };

static int check(enum precision precision, long double x, int category,
                 long double expected, int exceptions, int error)
{
    float (*volatile single)(float) = tgammaf;
    double (*volatile native)(double) = tgamma;
    long double (*volatile wide)(long double) = tgammal;
    long double result;
    feclearexcept(FE_ALL_EXCEPT);
    errno = 0;
    switch (precision) {
    case BINARY32: result = single((float)x); break;
    case BINARY64: result = native((double)x); break;
    default: result = wide(x); break;
    }
    int observed_errno = errno;
    int flags = fetestexcept(FE_ALL_EXCEPT);
    int observed_category = precision == BINARY32 ? fpclassify((float)result) :
                            precision == BINARY64 ? fpclassify((double)result) :
                            fpclassify(result);
    if (observed_category == category &&
        ((category != FP_NORMAL && category != FP_SUBNORMAL) || result == expected) &&
        ((category != FP_INFINITE && category != FP_ZERO) || !!signbit(result) == !!signbit(expected)) &&
        (flags & exceptions) == exceptions && (!error || observed_errno == error))
        return 0;
    printf("tgamma precision=%d x=%g class=%d negative=%d flags=%d errno=%d\n",
           precision, (double)x, observed_category, !!signbit(result), flags, observed_errno);
    return 1;
}

int main(void)
{
    const struct {
        long double x;
        int category;
        long double expected;
        int exceptions, error;
    } cases[] = {
        {0, FP_INFINITE, 1, FE_DIVBYZERO, ERANGE}, {-0.L, FP_INFINITE, -1, FE_DIVBYZERO, ERANGE},
        {-1, FP_NAN, 0, FE_INVALID, EDOM}, {-10, FP_NAN, 0, FE_INVALID, EDOM},
        {-INFINITY, FP_NAN, 0, FE_INVALID, EDOM}, {INFINITY, FP_INFINITE, 1, 0, 0},
        {NAN, FP_NAN, 0, 0, 0}, {1, FP_NORMAL, 1, 0, 0},
        {2, FP_NORMAL, 1, 0, 0}, {4, FP_NORMAL, 6, 0, 0}
    };
    const int overflowing[] = {36, 172, 2000};
    const long double maximum[] = {FLT_MAX, DBL_MAX, LDBL_MAX};
    const long double smallest[] = {0x1p-149L, 0x1p-1074L, 0x1p-16494L};
    fenv_t saved;
    feholdexcept(&saved);
    fesetround(FE_TONEAREST);
    int failures = 0;
    for (int prec = BINARY32; prec <= BINARY128; ++prec) {
        fesetround(FE_TONEAREST);
        for (unsigned i = 0; i < sizeof cases / sizeof cases[0]; ++i)
            failures += check(prec, cases[i].x, cases[i].category, cases[i].expected,
                              cases[i].exceptions, cases[i].error);
        failures += check(prec, overflowing[prec], FP_INFINITE, 1, FE_OVERFLOW, ERANGE);
        failures += check(prec, 4096, FP_INFINITE, 1, FE_OVERFLOW, ERANGE);
        failures += check(prec, -4096.5L, FP_ZERO, -0.L, FE_UNDERFLOW, ERANGE);
        fesetround(FE_DOWNWARD);
        failures += check(prec, 4096, FP_NORMAL, maximum[prec], FE_OVERFLOW, ERANGE);
        failures += check(prec, -4096.5L, FP_SUBNORMAL, -smallest[prec], FE_UNDERFLOW, ERANGE);
    }
    fesetenv(&saved);
    printf("Gamma poles, factorials and overflow: %d failures\n", failures);
    return failures != 0;
}
