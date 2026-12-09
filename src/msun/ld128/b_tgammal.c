/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2024 The FreeBSD Foundation
 */

/*
 * This is a pure C function generously donated by ARM.
 * See src/contrib/arm-optimized-routines/math/tgamma128.[ch].
 */
/* Bootstrap GCC can pick an older include-fixed math.h whose fpclassify
 * narrows long double. The gamma algorithm must inspect the original type. */
#undef fpclassify
#define fpclassify(x) __builtin_fpclassify(FP_NAN, FP_INFINITE, FP_NORMAL, FP_SUBNORMAL, FP_ZERO, (x))
#include <errno.h>
static long double tgamma128(long double);
#include "tgamma128.c"

long double
tgammal(long double x)
{
    long double result = tgamma128(x);
    if (__builtin_isnan(x) || x == __builtin_infl())
        return result;
    if (__builtin_isnan(result))
        errno = EDOM;
    else if (__builtin_isinf(result) || __builtin_fabsl(result) < LDBL_MIN ||
             x > max_x || (__builtin_fabsl(result) == LDBL_MAX && __builtin_fabsl(x) < LDBL_MIN))
        errno = ERANGE;
    return result;
}
