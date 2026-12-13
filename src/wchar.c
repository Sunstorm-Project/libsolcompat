/* Wide string and memory functions for Solaris 7. */

#include <wchar.h>
#include <locale.h>
#include <wctype.h>
#include <string.h>
#include <stdlib.h>
#include <limits.h>
#include <errno.h>

/* ================================================================
 * Wide memory operations
 * ================================================================ */

wchar_t *
wmemchr(const wchar_t *s, wchar_t c, size_t n)
{
    while (n-- > 0) {
        if (*s == c)
            return (wchar_t *)s;
        s++;
    }
    return NULL;
}

int
wmemcmp(const wchar_t *s1, const wchar_t *s2, size_t n)
{
    while (n-- > 0) {
        if (*s1 != *s2)
            return (*s1 > *s2) ? 1 : -1;
        s1++;
        s2++;
    }
    return 0;
}

wchar_t *
wmemcpy(wchar_t *dest, const wchar_t *src, size_t n)
{
    return (wchar_t *)memcpy(dest, src, n * sizeof(wchar_t));
}

wchar_t *
wmemmove(wchar_t *dest, const wchar_t *src, size_t n)
{
    return (wchar_t *)memmove(dest, src, n * sizeof(wchar_t));
}

wchar_t *
wmemset(wchar_t *s, wchar_t c, size_t n)
{
    wchar_t *p = s;
    while (n-- > 0)
        *p++ = c;
    return s;
}

/* ================================================================
 * Wide string search
 * ================================================================ */

wchar_t *
wcsstr(const wchar_t *haystack, const wchar_t *needle)
{
    size_t needle_len;
    if (*needle == L'\0')
        return (wchar_t *)haystack;
    needle_len = wcslen(needle);
    while (*haystack != L'\0') {
        if (*haystack == *needle && wcsncmp(haystack, needle, needle_len) == 0)
            return (wchar_t *)haystack;
        haystack++;
    }
    return NULL;
}

/*
 * wcsdup — duplicate a wide string (POSIX 2008).
 */
wchar_t *
wcsdup(const wchar_t *s)
{
    size_t byte_count = (wcslen(s) + 1) * sizeof(wchar_t);
    wchar_t *copy = (wchar_t *)malloc(byte_count);
    if (copy != NULL)
        memcpy(copy, s, byte_count);
    return copy;
}

/*
 * wcsnlen — bounded wide string length (POSIX 2008).
 */
size_t
wcsnlen(const wchar_t *s, size_t maxlen)
{
    size_t count = 0;
    while (count < maxlen && s[count] != L'\0')
        count++;
    return count;
}

wchar_t *wcpcpy(wchar_t *dst, const wchar_t *src)
{
    while ((*dst = *src++) != L'\0')
        ++dst;
    return dst;
}

wchar_t *wcpncpy(wchar_t *dst, const wchar_t *src, size_t n)
{
    size_t count = wcsnlen(src, n);
    wmemcpy(dst, src, count);
    wmemset(dst + count, L'\0', n - count);
    return dst + count;
}

size_t wcslcpy(wchar_t *dst, const wchar_t *src, size_t size)
{
    size_t length = wcslen(src);
    if (size) {
        size_t copy = length < size ? length : size - 1;
        wmemcpy(dst, src, copy);
        dst[copy] = L'\0';
    }
    return length;
}

size_t wcslcat(wchar_t *dst, const wchar_t *src, size_t size)
{
    size_t used = wcsnlen(dst, size);
    if (used == size)
        return size + wcslen(src);
    return used + wcslcpy(dst + used, src, size - used);
}

int wcsncasecmp(const wchar_t *a, const wchar_t *b, size_t n)
{
    while (n--) {
        wint_t x = towlower(*a++), y = towlower(*b++);
        if (x != y)
            return x < y ? -1 : 1;
        if (!x)
            break;
    }
    return 0;
}

int wcscasecmp(const wchar_t *a, const wchar_t *b)
{
    return wcsncasecmp(a, b, (size_t)-1);
}

static unsigned wide_digit(wchar_t c)
{
    if (c >= L'0' && c <= L'9') return c - L'0';
    if (c >= L'A' && c <= L'Z') return c - L'A' + 10;
    if (c >= L'a' && c <= L'z') return c - L'a' + 10;
    return 36;
}

/* Consume all valid digits even after overflow, preserving the end pointer. */
static unsigned long long wide_integer(const wchar_t *s, wchar_t **end, int base,
                                  locale_t loc, int is_signed, int *negative,
                                  unsigned long long maximum)
{
    const wchar_t *p = s;
    if (end) *end = (wchar_t *)s;
    if (base != 0 && (base < 2 || base > 36)) {
        errno = EINVAL;
        return 0;
    }
    while (iswspace_l(*p, loc)) ++p;
    *negative = *p == L'-';
    if (*negative || *p == L'+') ++p;
    if ((!base || base == 16) && *p == L'0' && (p[1] == L'x' || p[1] == L'X') &&
        wide_digit(p[2]) < 16) {
        p += 2;
        base = 16;
    } else if (!base) {
        base = *p == L'0' ? 8 : 10;
    }
    unsigned long long limit = maximum + (is_signed && *negative);
    unsigned long long cutoff = limit / (unsigned)base;
    unsigned last = limit % (unsigned)base;
    unsigned long long value = 0;
    unsigned digit;
    int overflow = 0;
    const wchar_t *first = p;
    while ((digit = wide_digit(*p)) < (unsigned)base) {
        if (value > cutoff || (value == cutoff && digit > last))
            overflow = 1;
        else
            value = value * (unsigned)base + digit;
        ++p;
    }
    if (end && p != first) *end = (wchar_t *)p;
    if (overflow) {
        errno = ERANGE;
        if (!is_signed) *negative = 0;
        return limit;
    }
    return value;
}

long wcstol_l(const wchar_t *s, wchar_t **end, int base, locale_t loc)
{
    int negative = 0;
    unsigned long value = wide_integer(s, end, base, loc, 1, &negative, LONG_MAX);
    if (negative && value > LONG_MAX) return LONG_MIN;
    return negative ? -(long)value : (long)value;
}

unsigned long wcstoul_l(const wchar_t *s, wchar_t **end, int base, locale_t loc)
{
    int negative = 0;
    unsigned long value = wide_integer(s, end, base, loc, 0, &negative, ULONG_MAX);
    return negative ? 0UL - value : value;
}

long wcstol(const wchar_t *s, wchar_t **end, int base)
{
    return wcstol_l(s, end, base, uselocale(NULL));
}

unsigned long wcstoul(const wchar_t *s, wchar_t **end, int base)
{
    return wcstoul_l(s, end, base, uselocale(NULL));
}

long long wcstoll(const wchar_t *s, wchar_t **end, int base)
{
    int negative = 0;
    unsigned long long value = wide_integer(s, end, base, uselocale(NULL),
                                             1, &negative, LLONG_MAX);
    if (negative && value > LLONG_MAX) return LLONG_MIN;
    return negative ? -(long long)value : (long long)value;
}

unsigned long long wcstoull(const wchar_t *s, wchar_t **end, int base)
{
    int negative = 0;
    unsigned long long value = wide_integer(s, end, base, uselocale(NULL),
                                             0, &negative, ULLONG_MAX);
    return negative ? 0ULL - value : value;
}
