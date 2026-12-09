/*
 * math.c — Comprehensive C99 math functions for Solaris 7
 *
 * Solaris 7's libm only has double-precision versions of most math
 * functions. This file provides:
 *   - All missing double-precision C99 functions (round, trunc, log2,
 *     exp2, tgamma, nearbyint, lrint, lround, nan, remquo, scalbln, etc.)
 *   - ALL float-precision (f-suffix) wrappers
 *   - ALL long-double-precision (l-suffix) wrappers
 *     (SPARC binary128 transcendental implementations are in src/msun.)
 *   - fpclassify / __fpclassifyf / __fpclassifyd helpers
 */

#include <math.h>
#include <float.h>
#include <limits.h>
#include <fenv.h>
#include <stdint.h>
#include <string.h>
#include <errno.h>
#include <ieeefp.h>   /* Solaris: finite(), isnand(), fpclass() */

/* ================================================================
 * fpclassify helpers
 * ================================================================ */

int
solcompat_fpclassify_d(double x)
{
    fpclass_t c = fpclass(x);
    switch (c) {
    case FP_SNAN:
    case FP_QNAN:
        return 0; /* FP_NAN */
    case FP_NINF:
    case FP_PINF:
        return 1; /* FP_INFINITE */
    case FP_NZERO:
    case FP_PZERO:
        return 2; /* FP_ZERO */
    case FP_NDENORM:
    case FP_PDENORM:
        return 3; /* FP_SUBNORMAL */
    case FP_NNORM:
    case FP_PNORM:
    default:
        return 4; /* FP_NORMAL */
    }
}

int
solcompat_fpclassify_f(float x)
{
    uint32_t magnitude;
    memcpy(&magnitude, &x, sizeof magnitude);
    magnitude &= UINT32_C(0x7fffffff);
    if (magnitude > UINT32_C(0x7f800000)) return FP_NAN;
    if (magnitude == UINT32_C(0x7f800000)) return FP_INFINITE;
    if (magnitude == 0) return FP_ZERO;
    return magnitude < UINT32_C(0x00800000) ? FP_SUBNORMAL : FP_NORMAL;
}

int __fpclassifyf(float x)  { return solcompat_fpclassify_f(x); }
int __fpclassifyd(double x)  { return solcompat_fpclassify_d(x); }

/* ================================================================
 * Missing double-precision functions
 * ================================================================ */

double
round(double x)
{
    double magnitude, integral;
    /* Adding 0.5 first rounds odd integers above 2^52 to the next even
     * integer, and loses the sign of zero. Round the fraction instead. */
    if (!finite(x) || x == 0.0)
        return x;
    magnitude = fabs(x);
    integral = floor(magnitude);
    if (magnitude - integral >= 0.5)
        integral += 1.0;
    return copysign(integral, x);
}

double
trunc(double x)
{
    return (x >= 0.0) ? floor(x) : ceil(x);
}

double
log2(double x)
{
    return log(x) / 0.6931471805599453094172321;  /* 1/ln(2) */
}

double
exp2(double x)
{
    return pow(2.0, x);
}

double
fdim(double x, double y)
{
    if (isnand(x) || isnand(y))
        return x + y;
    return (x > y) ? (x - y) : 0.0;
}

double
fmin(double x, double y)
{
    if (isnand(x)) return y;
    if (isnand(y)) return x;
    return (x < y) ? x : y;
}

double
fmax(double x, double y)
{
    if (isnand(x)) return y;
    if (isnand(y)) return x;
    return (x > y) ? x : y;
}

double
tgamma(double x)
{
    long double value = tgammal(x);
    if (__builtin_isfinite(value) && (__builtin_fabsl(value) > DBL_MAX ||
        (value != 0.0L && __builtin_fabsl(value) < DBL_MIN)))
        errno = ERANGE;
    return (double)value;
}

double
nearbyint(double x)
{
    /* rint uses the current rounding mode but can raise inexact. Preserve
     * existing flags and propagate invalid for a signaling NaN. */
    fenv_t env;
    feholdexcept(&env);
    double result = rint(x);
    feclearexcept(FE_INEXACT);
    feupdateenv(&env);
    return result;
}

long int
lrint(double x)
{
    return (long int)rint(x);
}

long int
lround(double x)
{
    return (long int)round(x);
}

long long int
llrint(double x)
{
    return (long long int)rint(x);
}

long long int
llround(double x)
{
    return (long long int)round(x);
}

double
nan(const char *tagp)
{
    (void)tagp;
    return __builtin_nan("");
}

double
remquo(double x, double y, int *quo)
{
    double r = remainder(x, y);
    /* Reduce before integer conversion: x/y can exceed int or double
     * range. Modulo 8 preserves the required low three quotient bits.
     * Divide before subtracting to avoid overflow in reduced-r. */
    if (quo) {
        *quo = 0;
        if (finite(x) && finite(y) && y != 0.0) {
            double magnitude = fabs(y);
            double reduced = magnitude <= DBL_MAX / 8.0
                           ? fmod(x, magnitude * 8.0) : x;
            double q = rint(reduced / y - r / y);
            int bits = (int)fmod(fabs(q), 8.0);
            *quo = ((x < 0.0) != (y < 0.0)) ? -bits : bits;
        }
    }
    return r;
}

double
scalbln(double x, long int n)
{
    return scalbn(x, (int)n);
}

/* ================================================================
 * Float wrappers — cast through double
 * ================================================================ */

float fabsf(float x)  { return __builtin_fabsf(x); }
float sqrtf(float x)  { return (float)sqrt((double)x); }
float sinf(float x)   { return (float)sin((double)x); }
float cosf(float x)   { return (float)cos((double)x); }
float tanf(float x)   { return (float)tan((double)x); }
float asinf(float x)  { return (float)asin((double)x); }
float acosf(float x)  { return (float)acos((double)x); }
float atanf(float x)  { return (float)atan((double)x); }
float sinhf(float x)  { return (float)sinh((double)x); }
float coshf(float x)  { return (float)cosh((double)x); }
float tanhf(float x)  { return (float)tanh((double)x); }
float asinhf(float x) { return (float)asinh((double)x); }
float acoshf(float x) { return (float)acosh((double)x); }
float atanhf(float x) { return (float)atanh((double)x); }
float expf(float x)   { return (float)exp((double)x); }
float expm1f(float x) { return (float)expm1((double)x); }
float exp2f(float x)  { return (float)exp2((double)x); }
float logf(float x)   { return (float)log((double)x); }
float log10f(float x) { return (float)log10((double)x); }
float log1pf(float x) { return (float)log1p((double)x); }
float log2f(float x)  { return (float)log2((double)x); }
float logbf(float x)  { return (float)logb((double)x); }
float cbrtf(float x)  { return (float)cbrt((double)x); }
float ceilf(float x)  { return (float)ceil((double)x); }
float floorf(float x) { return (float)floor((double)x); }
float truncf(float x) { return (float)trunc((double)x); }
float roundf(float x) { return (float)round((double)x); }
float rintf(float x)   { return (float)rint((double)x); }
float nearbyintf(float x) { return (float)nearbyint((double)x); }
float erff(float x)    { return (float)erf((double)x); }
float erfcf(float x)   { return (float)erfc((double)x); }
float lgammaf(float x) { return (float)lgamma((double)x); }
float tgammaf(float x)
{
    long double value = tgammal(x);
    if (__builtin_isfinite(value) && (__builtin_fabsl(value) > FLT_MAX ||
        (value != 0.0L && __builtin_fabsl(value) < FLT_MIN)))
        errno = ERANGE;
    return (float)value;
}
int   ilogbf(float x)  { return ilogb((double)x); }
float nanf(const char *tagp) { (void)tagp; return __builtin_nanf(""); }

/* Binary float */
float powf(float x, float y)        { return (float)pow((double)x, (double)y); }
float fmodf(float x, float y)       { return (float)fmod((double)x, (double)y); }
float atan2f(float x, float y)      { return (float)atan2((double)x, (double)y); }
float copysignf(float x, float y)
{
    uint32_t magnitude, sign;
    memcpy(&magnitude, &x, sizeof magnitude);
    memcpy(&sign, &y, sizeof sign);
    magnitude = (magnitude & UINT32_C(0x7fffffff)) | (sign & UINT32_C(0x80000000));
    memcpy(&x, &magnitude, sizeof x);
    return x;
}
float nextafterf(float x, float y)
{
    uint32_t bits;
    if (__builtin_isnan(x) || __builtin_isnan(y))
        return x + y;
    if (x == y)
        return y;
    memcpy(&bits, &x, sizeof(bits));
    if (x == 0)
        bits = y < 0 ? 0x80000001U : 1U;
    else if ((x < y) == (x > 0))
        ++bits;
    else
        --bits;
    memcpy(&x, &bits, sizeof(x));
    if (__builtin_isinf(x) || (bits & 0x7f800000U) == 0) {
        errno = ERANGE;
        feraiseexcept((__builtin_isinf(x) ? FE_OVERFLOW : FE_UNDERFLOW) | FE_INEXACT);
    }
    return x;
}
float remainderf(float x, float y)  { return (float)remainder((double)x, (double)y); }
float remquof(float x, float y, int *quo) { return (float)remquo((double)x, (double)y, quo); }
float hypotf(float x, float y)      { return (float)hypot((double)x, (double)y); }
float fdimf(float x, float y)       { return (float)fdim((double)x, (double)y); }
float fminf(float x, float y)       { return (float)fmin((double)x, (double)y); }
float fmaxf(float x, float y)       { return (float)fmax((double)x, (double)y); }
float scalbnf(float x, int n)       { return (float)scalbn((double)x, n); }
float scalblnf(float x, long int n) { return (float)scalbln((double)x, n); }

/* Special float */
float ldexpf(float x, int e)     { return (float)ldexp((double)x, e); }
float frexpf(float x, int *e)    { return (float)frexp((double)x, e); }
float modff(float x, float *iptr) {
    double di;
    double r = modf((double)x, &di);
    *iptr = (float)di;
    return (float)r;
}

/* Rounding / integer conversion */
long int      lrintf(float x)  { return lrint((double)x); }
long int      lroundf(float x) { return lround((double)x); }
long long int llrintf(float x) { return llrint((double)x); }
long long int llroundf(float x){ return llround((double)x); }

/* ================================================================
 * Long double wrappers
 * Solaris 7/SPARC uses IEEE binary128 for long double.
 * ================================================================ */

/* Unary long double */
long double fabsl(long double x)  { return __builtin_fabsl(x); }
/* Solaris libc supplies this quad-precision compiler runtime operation. */
extern long double _Q_sqrt(long double);
long double sqrtl(long double x)
{
    if (!__builtin_isnan(x) && x < 0.0L)
        errno = EDOM;
    return _Q_sqrt(x);
}
long double logbl(long double x)
{
    if (x == 0.0L)
        return -1.0L / __builtin_fabsl(x);
    if (!__builtin_isfinite(x))
        return x * x;
    return (long double)ilogbl(x);
}
/* On SPARC the sign and exponent occupy the leading 16 bits of the
 * binary128 value. Clear the fractional significand bits without raising
 * inexact, including when the integer part is wider than a machine word. */
long double truncl(long double x)
{
    _Static_assert(LDBL_MANT_DIG == 113 && sizeof(long double) == 16 &&
                   __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__,
                   "SPARC binary128 layout required");
    uint32_t words[4];
    int exponent, discard, i;
    memcpy(words, &x, sizeof words);
    exponent = (int)((words[0] >> 16) & 0x7fff) - 16383;
    if (exponent == 16384)
        return x + x;
    if (exponent < 0)
        return __builtin_copysignl(0.0L, x);
    discard = 112 - exponent;
    for (i = 3; discard > 0; --i, discard -= 32) {
        if (discard >= 32)
            words[i] = 0;
        else
            words[i] &= UINT32_MAX << discard;
    }
    memcpy(&x, words, sizeof words);
    return x;
}

long double ceill(long double x)
{
    long double i = truncl(x);
    return x > i ? i + 1.0L : i;
}

long double floorl(long double x)
{
    long double i = truncl(x);
    return x < i ? i - 1.0L : i;
}

long double roundl(long double x)
{
    long double i = truncl(x);
    if (__builtin_isfinite(x) && __builtin_fabsl(x - i) >= 0.5L)
        i += __builtin_copysignl(1.0L, x);
    return i;
}

long double nearbyintl(long double x)
{
    long double i = truncl(x), fraction, half;
    if (!__builtin_isfinite(x) || i == x)
        return i;
    switch (fegetround()) {
    case FE_DOWNWARD: return x < i ? i - 1.0L : i;
    case FE_UPWARD: return x > i ? i + 1.0L : i;
    case FE_TOWARDZERO: return i;
    }
    fraction = __builtin_fabsl(x - i);
    if (fraction < 0.5L)
        return i;
    half = i * 0.5L;
    if (fraction == 0.5L && truncl(half) == half)
        return i;
    return i + __builtin_copysignl(1.0L, x);
}

long double rintl(long double x)
{
    long double r = nearbyintl(x);
    if (__builtin_isfinite(x) && r != x)
        feraiseexcept(FE_INEXACT);
    return r;
}

int ilogbl(long double x)
{
    int exponent;
    if (!__builtin_isfinite(x) || x == 0)
        return ilogb((double)x);
    frexpl(x, &exponent);
    return exponent - 1;
}
long double nanl(const char *tagp){ (void)tagp; return __builtin_nanl(""); }

/* Binary long double */
long double copysignl(long double x, long double y)  { return __builtin_copysignl(x, y); }
long double nextafterl(long double x, long double y)
{
    int exponent;
    long double magnitude, fraction, step, result;
    if (__builtin_isnan(x) || __builtin_isnan(y))
        return x + y;
    if (x == y)
        return y;
    if (__builtin_isinf(x))
        return __builtin_copysignl(LDBL_MAX, x);
    magnitude = __builtin_fabsl(x);
    if (magnitude == LDBL_MAX && (x < y) == (x > 0)) {
        errno = ERANGE;
        feraiseexcept(FE_OVERFLOW | FE_INEXACT);
        return __builtin_copysignl(__builtin_infl(), x);
    }
    if (magnitude <= LDBL_MIN) {
        step = LDBL_MIN * LDBL_EPSILON;
    } else {
        fraction = frexpl(magnitude, &exponent);
        if (fraction == 0.5L && (x < y) != (x > 0))
            --exponent;
        step = scalbnl(1.0L, exponent - LDBL_MANT_DIG);
    }
    result = x < y ? x + step : x - step;
    if (result == 0)
        result = __builtin_copysignl(0.0L, x);
    if (__builtin_fabsl(result) < LDBL_MIN) {
        errno = ERANGE;
        feraiseexcept(FE_UNDERFLOW | FE_INEXACT);
    }
    return result;
}
/* Binary long division. The scaled significands are at most two apart
 * in ratio at each subtraction, so subtraction and doubling are exact.
 * remquo only needs the three least significant quotient bits. */
static long double reduce_modulus(long double x, long double y, int *quotient)
{
    long double remainder, divisor, dividend, unit;
    int shift, ex, ey, er, bits = 0;
    if (quotient)
        *quotient = 0;
    if (__builtin_isnan(x) || __builtin_isnan(y))
        return x + y;
    if (__builtin_isinf(x) || y == 0.0L) {
        errno = EDOM;
        feraiseexcept(FE_INVALID);
        return __builtin_nanl("");
    }
    if (x == 0.0L || __builtin_isinf(y))
        return x;

    divisor = __builtin_fabsl(y);
    remainder = __builtin_fabsl(x);
    unit = frexpl(divisor, &ey);
    if (remainder >= divisor) {
        dividend = frexpl(remainder, &ex);
        for (shift = ex - ey; ; --shift) {
            bits = (bits << 1) & 7;
            if (dividend >= unit) {
                dividend -= unit;
                bits |= 1;
            }
            if (shift == 0)
                break;
            if (dividend == 0.0L) {
                bits = shift >= 3 ? 0 : (bits << shift) & 7;
                break;
            }
            dividend *= 2.0L;
        }
        remainder = scalbnl(dividend, ey);
    }
    if (quotient) {
        /* Compare twice the remainder with the divisor without overflow
         * or underflow. At exactly half, select the even quotient. */
        long double fraction = frexpl(remainder, &er);
        if (remainder != 0.0L &&
            (er == ey || (er == ey - 1 &&
             (fraction > unit || (fraction == unit && (bits & 1)))))) {
            remainder -= divisor;
            bits = (bits + 1) & 7;
        }
        *quotient = (x < 0.0L) != (y < 0.0L) ? -bits : bits;
    }
    if (remainder == 0.0L)
        return __builtin_copysignl(0.0L, x);
    return x < 0.0L ? -remainder : remainder;
}

long double fmodl(long double x, long double y)
{
    return reduce_modulus(x, y, NULL);
}

long double remquol(long double x, long double y, int *quo)
{
    return reduce_modulus(x, y, quo);
}

long double remainderl(long double x, long double y)
{
    int quo;
    return reduce_modulus(x, y, &quo);
}

long double fdiml(long double x, long double y)
{
    long double diff;
    if (__builtin_isnan(x) || __builtin_isnan(y))
        return x + y;
    if (x <= y)
        return 0.0L;
    diff = x - y;
    if (__builtin_isinf(diff) && __builtin_isfinite(x) && __builtin_isfinite(y))
        errno = ERANGE;
    return diff;
}

long double fminl(long double x, long double y)
{
    if (__builtin_isnan(x)) return y;
    if (__builtin_isnan(y)) return x;
    if (x == y) return __builtin_signbit(x) ? x : y;
    return x < y ? x : y;
}

long double fmaxl(long double x, long double y)
{
    if (__builtin_isnan(x)) return y;
    if (__builtin_isnan(y)) return x;
    if (x == y) return __builtin_signbit(x) ? y : x;
    return x > y ? x : y;
}

/* Keep intermediate powers normal. For a scale larger than the exponent
 * range, the extra mantissa bits leave the subnormal rounding to the
 * final multiplication. The bounds also handle LONG_MIN without negation. */
long double scalblnl(long double x, long n)
{
    const int high = LDBL_MAX_EXP - 1;
    const int low = LDBL_MIN_EXP - 1 + LDBL_MANT_DIG;
    long double scale = 1.0L;
    long double factor;
    int i;

    if (!__builtin_isfinite(x) || x == 0.0L)
        return x;
    for (i = 0; i < 2 && n > high; ++i) {
        x *= LDBL_MAX / (2.0L - LDBL_EPSILON);
        n -= high;
    }
    for (i = 0; i < 2 && n < LDBL_MIN_EXP - 1; ++i) {
        x *= LDBL_MIN * (2.0L / LDBL_EPSILON);
        n -= low;
    }
    if (n > high)
        n = high;
    if (n < LDBL_MIN_EXP - 1)
        n = LDBL_MIN_EXP - 1;
    factor = n < 0 ? 0.5L : 2.0L;
    if (n < 0)
        n = -n;
    while (n) {
        if (n & 1)
            scale *= factor;
        n >>= 1;
        if (n)
            factor *= factor;
    }
    x *= scale;
    if (x == 0.0L || __builtin_isinf(x))
        errno = ERANGE;
    return x;
}

long double scalbnl(long double x, int n) { return scalblnl(x, n); }
long double ldexpl(long double x, int n) { return scalblnl(x, n); }
/* frexpl is implemented without narrowing in src/frexpl.c. */
long double modfl(long double x, long double *iptr) {
    *iptr = truncl(x);
    if (x == *iptr)
        return __builtin_copysignl(0.0L, x);
    return x - *iptr;
}

/* Check bounds before converting. Both signed integer ranges fit exactly
 * in the 113-bit significand, including their positive endpoints. */
static long long checked_integer(long double x, long long low, long long high)
{
    if (!__builtin_isfinite(x) || x < low || x > high) {
        feraiseexcept(FE_INVALID);
        return low;
    }
    return (long long)x;
}

long lrintl(long double x) { return (long)checked_integer(rintl(x), LONG_MIN, LONG_MAX); }
long lroundl(long double x) { return (long)checked_integer(roundl(x), LONG_MIN, LONG_MAX); }
long long llrintl(long double x) { return checked_integer(rintl(x), LLONG_MIN, LLONG_MAX); }
long long llroundl(long double x) { return checked_integer(roundl(x), LLONG_MIN, LLONG_MAX); }

/* Compare with the full-width direction before selecting a neighbor. */
double nexttoward(double x, long double y)
{
    if (__builtin_isnan(x) || __builtin_isnan(y) || x == y)
        return __builtin_isnan(x) ? x + (double)y : (double)y;
    return nextafter(x, x < y ? __builtin_inf() : -__builtin_inf());
}

float nexttowardf(float x, long double y)
{
    if (__builtin_isnan(x) || __builtin_isnan(y) || x == y)
        return __builtin_isnan(x) ? x + (float)y : (float)y;
    return nextafterf(x, x < y ? __builtin_inff() : -__builtin_inff());
}
long double nexttowardl(long double x, long double y) { return nextafterl(x, y); }

/* ================================================================
 * C99 complex math
 * Solaris 7 has no complex math support in libm.
 * ================================================================ */

/*
 * cexp — complex exponential: cexp(a+bi) = e^a * (cos(b) + i*sin(b))
 * Used by libsvgtiny for SVG arc path calculations.
 */
double _Complex
cexp(double _Complex z)
{
    double a = __real__ z;
    double b = __imag__ z;
    double ea = exp(a);
    double _Complex result;
    __real__ result = ea * cos(b);
    __imag__ result = ea * sin(b);
    return result;
}
