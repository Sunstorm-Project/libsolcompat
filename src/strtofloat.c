/*
 * Floating conversion from musl v1.2.5 src/internal/floatscan.c,
 * revision 0784374d561435f7c787a555aeab8ede699ed298.
 * Adapted for a string cursor and the Solaris locale radix character.
 *
 * Copyright © 2005-2020 Rich Felker, et al.
 *
 * Permission is hereby granted, free of charge, to any person obtaining
 * a copy of this software and associated documentation files (the
 * "Software"), to deal in the Software without restriction, including
 * without limitation the rights to use, copy, modify, merge, publish,
 * distribute, sublicense, and/or sell copies of the Software, and to
 * permit persons to whom the Software is furnished to do so, subject to
 * the following conditions:
 *
 * The above copyright notice and this permission notice shall be
 * included in all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,
 * EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
 * MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.
 * IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY
 * CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT,
 * TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE
 * SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
 */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <locale.h>
#include <langinfo.h>
#include <math.h>
#include <float.h>
#include <fenv.h>
#include <limits.h>
#include <errno.h>
#include <ctype.h>
#include <wchar.h>
#include <wctype.h>
#include "locale_impl.h"

struct input {
    const unsigned char *bytes;
    const wchar_t *wide;
    size_t next;
    const char *radix;
    size_t radix_length;
    wchar_t wide_radix;
};

/* A wide radix occupies one input position. Non-ASCII characters outside
 * the radix terminate a number without becoming digits through narrowing. */
enum { WIDE_RADIX = UCHAR_MAX + 1, NON_ASCII };

static int next_char(struct input *f)
{
    if (!f->wide) return f->bytes[f->next++];
    wchar_t c = f->wide[f->next++];
    if (c && c == f->wide_radix) return WIDE_RADIX;
    return (unsigned long)c < 128 ? (int)c : NON_ASCII;
}

static int at_radix(const struct input *f, int c)
{
    if (f->wide) return c == WIDE_RADIX;
    return c == (unsigned char)f->radix[0] &&
           !strncmp((const char *)f->bytes + f->next, f->radix + 1, f->radix_length - 1);
}

#if LDBL_MANT_DIG == 53 && LDBL_MAX_EXP == 1024

#define LD_B1B_DIG 2
#define LD_B1B_MAX 9007199, 254740991
#define KMAX 128

#elif LDBL_MANT_DIG == 64 && LDBL_MAX_EXP == 16384

#define LD_B1B_DIG 3
#define LD_B1B_MAX 18, 446744073, 709551615
#define KMAX 2048

#elif LDBL_MANT_DIG == 113 && LDBL_MAX_EXP == 16384

#define LD_B1B_DIG 4
#define LD_B1B_MAX 10384593, 717069655, 257060992, 658440191
#define KMAX 2048

#else
#error Unsupported long double representation
#endif

#define MASK (KMAX-1)

static long long scanexp(struct input *f)
{
	int c;
	int x;
	long long y;
	int neg = 0;

	c = next_char(f);
	if (c=='+' || c=='-') {
		neg = (c=='-');
		c = next_char(f);
		if (c-'0'>=10U) --f->next;
	}
	if (c-'0'>=10U) {
		--f->next;
		return LLONG_MIN;
	}
	for (x=0; c-'0'<10U && x<INT_MAX/10; c = next_char(f))
		x = 10*x + c-'0';
	for (y=x; c-'0'<10U && y<LLONG_MAX/100; c = next_char(f))
		y = 10*y + c-'0';
	for (; c-'0'<10U; c = next_char(f));
	--f->next;
	return neg ? -y : y;
}


static long double decfloat(struct input *f, int c, int bits, int emin, int sign)
{
	uint32_t x[KMAX];
	static const uint32_t th[] = { LD_B1B_MAX };
	int i, j, k, a, z;
	long long lrp=0, dc=0;
	long long e10=0;
	int lnz = 0;
	int gotdig = 0, gotrad = 0;
	int rp;
	int e2;
	int emax = -emin-bits+3;
	int denormal = 0;
	long double y;
	long double frac=0;
	long double bias=0;
	static const int p10s[] = { 10, 100, 1000, 10000,
		100000, 1000000, 10000000, 100000000 };

	j=0;
	k=0;

	/* Don't let leading zeros consume buffer space */
	for (; c=='0'; c = next_char(f)) gotdig=1;
	if (at_radix(f, c)) {
		gotrad = 1;
		f->next += f->radix_length - 1;
		for (c = next_char(f); c=='0'; c = next_char(f)) gotdig=1, lrp--;
	}

	x[0] = 0;
	for (; c-'0'<10U || at_radix(f, c); c = next_char(f)) {
		if (at_radix(f, c)) {
			if (gotrad) break;
			gotrad = 1;
			f->next += f->radix_length - 1;
			lrp = dc;
		} else if (k < KMAX-3) {
			dc++;
			if (c!='0') lnz = dc;
			if (j) x[k] = x[k]*10 + c-'0';
			else x[k] = c-'0';
			if (++j==9) {
				k++;
				j=0;
			}
			gotdig=1;
		} else {
			dc++;
			if (c!='0') {
				lnz = (KMAX-4)*9;
				x[KMAX-4] |= 1;
			}
		}
	}
	if (!gotrad) lrp=dc;

	if (gotdig && (c|32)=='e') {
		e10 = scanexp(f);
		if (e10 == LLONG_MIN) {
			--f->next;
			e10 = 0;
		}
		lrp += e10;
	} else if (c>=0) {
		--f->next;
	}
	if (!gotdig) {
		errno = EINVAL;
		f->next = 0;
		return 0;
	}

	/* Handle zero specially to avoid nasty special cases later */
	if (!x[0]) return sign * 0.0;

	/* Optimize small integers (w/no exponent) and over/under-flow */
	if (lrp==dc && dc<10 && (bits>30 || x[0]>>bits==0))
		return sign * (long double)x[0];
	if (lrp > -emin/2) {
		errno = ERANGE;
		return sign * LDBL_MAX * LDBL_MAX;
	}
	if (lrp < emin-2*LDBL_MANT_DIG) {
		errno = ERANGE;
		return sign * LDBL_MIN * LDBL_MIN;
	}

	/* Align incomplete final B1B digit */
	if (j) {
		for (; j<9; j++) x[k]*=10;
		k++;
		j=0;
	}

	a = 0;
	z = k;
	e2 = 0;
	rp = lrp;

	/* Optimize small to mid-size integers (even in exp. notation) */
	if (lnz<9 && lnz<=rp && rp < 18) {
		if (rp == 9) return sign * (long double)x[0];
		if (rp < 9) return sign * (long double)x[0] / p10s[8-rp];
		int bitlim = bits-3*(int)(rp-9);
		if (bitlim>30 || x[0]>>bitlim==0)
			return sign * (long double)x[0] * p10s[rp-10];
	}

	/* Drop trailing zeros */
	for (; !x[z-1]; z--);

	/* Align radix point to B1B digit boundary */
	if (rp % 9) {
		int rpm9 = rp>=0 ? rp%9 : rp%9+9;
		int p10 = p10s[8-rpm9];
		uint32_t carry = 0;
		for (k=a; k!=z; k++) {
			uint32_t tmp = x[k] % p10;
			x[k] = x[k]/p10 + carry;
			carry = 1000000000/p10 * tmp;
			if (k==a && !x[k]) {
				a = (a+1 & MASK);
				rp -= 9;
			}
		}
		if (carry) x[z++] = carry;
		rp += 9-rpm9;
	}

	/* Upscale until desired number of bits are left of radix point */
	while (rp < 9*LD_B1B_DIG || (rp == 9*LD_B1B_DIG && x[a]<th[0])) {
		uint32_t carry = 0;
		e2 -= 29;
		for (k=(z-1 & MASK); ; k=(k-1 & MASK)) {
			uint64_t tmp = ((uint64_t)x[k] << 29) + carry;
			if (tmp > 1000000000) {
				carry = tmp / 1000000000;
				x[k] = tmp % 1000000000;
			} else {
				carry = 0;
				x[k] = tmp;
			}
			if (k==(z-1 & MASK) && k!=a && !x[k]) z = k;
			if (k==a) break;
		}
		if (carry) {
			rp += 9;
			a = (a-1 & MASK);
			if (a == z) {
				z = (z-1 & MASK);
				x[z-1 & MASK] |= x[z];
			}
			x[a] = carry;
		}
	}

	/* Downscale until exactly number of bits are left of radix point */
	for (;;) {
		uint32_t carry = 0;
		int sh = 1;
		for (i=0; i<LD_B1B_DIG; i++) {
			k = (a+i & MASK);
			if (k == z || x[k] < th[i]) {
				i=LD_B1B_DIG;
				break;
			}
			if (x[a+i & MASK] > th[i]) break;
		}
		if (i==LD_B1B_DIG && rp==9*LD_B1B_DIG) break;
		/* FIXME: find a way to compute optimal sh */
		if (rp > 9+9*LD_B1B_DIG) sh = 9;
		e2 += sh;
		for (k=a; k!=z; k=(k+1 & MASK)) {
			uint32_t tmp = x[k] & (1<<sh)-1;
			x[k] = (x[k]>>sh) + carry;
			carry = (1000000000>>sh) * tmp;
			if (k==a && !x[k]) {
				a = (a+1 & MASK);
				i--;
				rp -= 9;
			}
		}
		if (carry) {
			if ((z+1 & MASK) != a) {
				x[z] = carry;
				z = (z+1 & MASK);
			} else x[z-1 & MASK] |= 1;
		}
	}

	/* Assemble desired bits into floating point variable */
	for (y=i=0; i<LD_B1B_DIG; i++) {
		if ((a+i & MASK)==z) {
			x[z] = 0;
			z = (z+1 & MASK);
		}
		y = 1000000000.0L * y + x[a+i & MASK];
	}

	y *= sign;

	/* Limit precision for denormal results */
	if (bits > LDBL_MANT_DIG+e2-emin) {
		bits = LDBL_MANT_DIG+e2-emin;
		if (bits<0) bits=0;
		denormal = 1;
	}

	/* Calculate bias term to force rounding, move out lower bits */
	if (bits < LDBL_MANT_DIG) {
		bias = copysignl(scalbn(1, 2*LDBL_MANT_DIG-bits-1), y);
		frac = fmodl(y, scalbn(1, LDBL_MANT_DIG-bits));
		y -= frac;
		y += bias;
	}

	/* Process tail of decimal input so it can affect rounding */
	if ((a+i & MASK) != z) {
		uint32_t t = x[a+i & MASK];
		if (t < 500000000 && (t || (a+i+1 & MASK) != z))
			frac += 0.25*sign;
		else if (t > 500000000)
			frac += 0.75*sign;
		else if (t == 500000000) {
			if ((a+i+1 & MASK) == z)
				frac += 0.5*sign;
			else
				frac += 0.75*sign;
		}
		if (LDBL_MANT_DIG-bits >= 2 && !fmodl(frac, 1))
			frac++;
	}

	y += frac;
	y -= bias;

	if ((e2+LDBL_MANT_DIG & INT_MAX) > emax-5) {
		if (fabsl(y) >= 2/LDBL_EPSILON) {
			if (denormal && bits==LDBL_MANT_DIG+e2-emin)
				denormal = 0;
			y *= 0.5;
			e2++;
		}
		if (e2+LDBL_MANT_DIG>emax || (denormal && frac))
			errno = ERANGE;
	}

	/* Subtracting the rounding bias can leave a zero with the sign of
	 * the rounding direction. Conversion preserves the input sign. */
	return y == 0.0L ? copysignl(0.0L, sign) : scalbnl(y, e2);
}

/* Hex digits give exact bits. Keep the binary128 significand, its first
 * discarded bit, and whether any later bit was set. Round only after the
 * exponent is known, since subnormals retain fewer significant bits. */
static long double hexfloat(struct input *f, int precision, int min_lsb, int sign)
{
    unsigned char bits[LDBL_MANT_DIG + 1];
    size_t prefix_end = f->next - 1; /* the x in 0x */
    long long digits = 0, before_point = 0, leading = 0, exponent = 0;
    int stored = 0, first_bit = 0, point = 0, sticky = 0;
    int c, digit, bit, keep, guard, odd, round, increment, lsb;
    int max_exp = 3 - min_lsb - precision;
    long double mantissa = 0.0L;

    for (;;) {
        c = next_char(f);
        if (c - '0' < 10U) digit = c - '0';
        else if ((c | 32) - 'a' < 6U) digit = (c | 32) - 'a' + 10;
        else if (!point && at_radix(f, c)) {
            f->next += f->radix_length - 1;
            point = 1;
            continue;
        } else break;
        ++digits;
        if (!point) ++before_point;
        if (!stored && !digit) {
            ++leading;
            continue;
        }
        if (stored == sizeof(bits)) {
            sticky |= digit != 0;
            continue;
        }
        bit = 3;
        if (!stored) {
            while (!(digit & (1 << bit))) --bit;
            first_bit = bit;
        }
        for (; bit >= 0; --bit) {
            int value = (digit >> bit) & 1;
            if (stored < sizeof(bits)) bits[stored++] = value;
            else sticky |= value;
        }
    }
    if (!digits) {
        f->next = prefix_end;
        return sign * 0.0L;
    }
    if ((c | 32) == 'p') {
        size_t exponent_start = f->next - 1;
        exponent = scanexp(f);
        if (exponent == LLONG_MIN) {
            f->next = exponent_start;
            exponent = 0;
        }
    } else {
        --f->next;
    }
    if (!stored) return sign * 0.0L;
    exponent += 4 * (before_point - leading - 1) + first_bit;
    round = fegetround();
    if (exponent >= max_exp) goto overflow;
    if (exponent < min_lsb - 1) {
        guard = 0;
        sticky = 1;
        keep = 0;
        lsb = min_lsb;
    } else {
        lsb = (int)exponent - (precision - 1);
        if (lsb < min_lsb) lsb = min_lsb;
        keep = (int)exponent - lsb + 1;
        for (int i = 0; i < keep; ++i)
            mantissa = 2.0L * mantissa + (i < stored ? bits[i] : 0);
        guard = keep < stored && bits[keep];
        for (int i = keep + 1; i < stored; ++i) sticky |= bits[i];
    }
    if (guard || sticky) {
        odd = keep > 0 && keep <= stored && bits[keep - 1];
        increment = (round == FE_TONEAREST && guard && (sticky || odd)) ||
                    (round == FE_UPWARD && sign > 0) ||
                    (round == FE_DOWNWARD && sign < 0);
        if (increment) mantissa += 1.0L;
        if (exponent == max_exp - 1 && mantissa == ldexpl(1.0L, precision))
            goto overflow;
        if (lsb == min_lsb && mantissa < ldexpl(1.0L, precision - 1)) {
            errno = ERANGE;
            feraiseexcept(FE_UNDERFLOW | FE_INEXACT);
        } else {
            feraiseexcept(FE_INEXACT);
        }
    }
    return sign * scalbnl(mantissa, lsb);
overflow:
    errno = ERANGE;
    feraiseexcept(FE_OVERFLOW | FE_INEXACT);
    if (round == FE_TOWARDZERO || (round == FE_UPWARD && sign < 0) ||
        (round == FE_DOWNWARD && sign > 0))
        return sign * ldexpl(ldexpl(1.0L, precision) - 1.0L, max_exp - precision);
    return sign * HUGE_VALL;
}

static long double floatscan(struct input *f, int bits, int emin)
{
	int sign = 1;
	size_t i;
	int c;

	c = next_char(f);

	if (c=='+' || c=='-') {
		sign -= 2*(c=='-');
		c = next_char(f);
	}

	for (i=0; i<8 && (c|32)=="infinity"[i]; i++)
		if (i<7) c = next_char(f);
	if (i >= 3) {
		if (i!=8) {
			--f->next;
			for (; i>3; i--) --f->next;
		}
		return sign * INFINITY;
	}
	if (!i) for (i=0; i<3 && (c|32)=="nan"[i]; i++)
		if (i<2) c = next_char(f);
	if (i==3) {
		if (next_char(f) != '(') {
			--f->next;
			return copysignl(NAN, sign);
		}
		for (i=1; ; i++) {
			c = next_char(f);
			if (c-'0'<10U || c-'A'<26U || c-'a'<26U || c=='_')
				continue;
			if (c==')') return copysignl(NAN, sign);
			--f->next;
			while (i--) --f->next;
			return copysignl(NAN, sign);
		}
		return copysignl(NAN, sign);
	}

	if (i) {
		--f->next;
		errno = EINVAL;
		f->next = 0;
		return 0;
	}

	if (c=='0') {
		c = next_char(f);
		if ((c|32) == 'x')
			return hexfloat(f, bits, emin, sign);
		--f->next;
		c = '0';
	}

	return decfloat(f, c, bits, emin, sign);
}

static long double parse(const char *s, char **end, int bits, int min_lsb, locale_t loc)
{
    const char *radix = nl_langinfo_l(RADIXCHAR, loc);
    struct input input = { .bytes = (const unsigned char *)s };
    while (isspace_l(input.bytes[input.next], loc)) ++input.next;
    input.radix = *radix ? radix : ".";
    input.radix_length = strlen(input.radix);
    long double result = floatscan(&input, bits, min_lsb);
    if (end)
        *end = (char *)s + input.next;
    return result;
}

float strtof_l(const char *s, char **end, locale_t loc)
{
    return (float)parse(s, end, FLT_MANT_DIG, FLT_MIN_EXP - FLT_MANT_DIG, loc);
}

double strtod_l(const char *s, char **end, locale_t loc)
{
    return (double)parse(s, end, DBL_MANT_DIG, DBL_MIN_EXP - DBL_MANT_DIG, loc);
}

long double strtold_l(const char *s, char **end, locale_t loc)
{
    return parse(s, end, LDBL_MANT_DIG, LDBL_MIN_EXP - LDBL_MANT_DIG, loc);
}

float strtof(const char *s, char **end)
{
    return strtof_l(s, end, uselocale(NULL));
}

double strtod(const char *s, char **end)
{
    return strtod_l(s, end, uselocale(NULL));
}

long double strtold(const char *s, char **end)
{
    return strtold_l(s, end, uselocale(NULL));
}

double wcstod_l(const wchar_t *s, wchar_t **end, locale_t loc)
{
    const char *radix = nl_langinfo_l(RADIXCHAR, loc);
    struct input input = { .wide = s, .radix_length = 1 };
    if (!*radix) radix = ".";
    if ((unsigned char)radix[0] < 128 && !radix[1]) {
        input.wide_radix = (unsigned char)radix[0];
    } else {
        _LC_charmap_t *map = loc && loc != LC_GLOBAL_LOCALE ?
            loc->categories[LC_CTYPE].data->lc_charmap : __lc_charmap;
        mbstate_t state = {0};
        size_t length = strlen(radix);
        if (METHOD(map, mbrtowc)(map, &input.wide_radix, radix, length, &state) != length)
            input.wide_radix = 0;
    }
    while (iswspace_l(s[input.next], loc)) ++input.next;
    double result = (double)floatscan(&input, DBL_MANT_DIG, DBL_MIN_EXP - DBL_MANT_DIG);
    if (end) *end = (wchar_t *)s + input.next;
    return result;
}

double wcstod(const wchar_t *s, wchar_t **end)
{
    return wcstod_l(s, end, uselocale(NULL));
}
