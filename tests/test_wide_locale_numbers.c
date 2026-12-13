#include <locale.h>
#include <wchar.h>
#include <wctype.h>
#include <limits.h>
#include <errno.h>

int main(void)
{
    locale_t de = newlocale(LC_ALL_MASK, "de", NULL);
    locale_t c = newlocale(LC_ALL_MASK, "C", NULL);
    const wchar_t *bad = L"  +!";
    wchar_t *end;
    if (!de || !c) return 1;
    if (wcstod_l(L"  -1,25e1!", &end, de) != -12.5 || *end != L'!') return 2;
    if (!uselocale(de) || wcstod(L"+0x1,8p1!", &end) != 3 || *end != L'!') return 3;
    if (wcstod_l(L"1,25", &end, c) != 1 || *end != L',') return 4;
    if (wcstod_l(bad, &end, c) || end != bad) return 5;
    if (wcstod_l(L"13\u2603!", &end, c) != 13 || *end != 0x2603) return 6;
    if (wcstol_l(bad, &end, 0, de) || end != bad) return 7;
    if (wcstoul_l(L"   0x2a!", &end, 0, c) != 42 || *end != L'!') return 8;
    errno = 0;
    if (wcstol_l(L"2147483648!", &end, 10, de) != LONG_MAX || errno != ERANGE ||
        *end != L'!') return 9;
    errno = 0;
    if (wcstol_l(L"-2147483648!", &end, 10, c) != LONG_MIN || errno || *end != L'!') return 10;
    if (wcstoul_l(L"-1!", &end, 10, de) != ULONG_MAX || errno || *end != L'!') return 11;
    if (wcstoul_l(L"-4294967296!", &end, 10, c) != ULONG_MAX || errno != ERANGE ||
        *end != L'!') return 12;
    if (wcstoul_l(L"0x!", &end, 0, c) || *end != L'x') return 13;
    errno = 0;
    if (wcstol(L"-2147483649!", &end, 10) != LONG_MIN || errno != ERANGE ||
        *end != L'!') return 14;
    if (wcstoul(L"z!", &end, 36) != 35 || *end != L'!') return 15;
    errno = 0;
    if (wcstoll(L"-9223372036854775808!", &end, 10) != LLONG_MIN || errno || *end != L'!') return 16;
    if (wcstoll(L"9223372036854775808!", &end, 10) != LLONG_MAX || errno != ERANGE || *end != L'!') return 17;
    errno = 0;
    if (wcstoull(L"0xffffffffffffffff!", &end, 0) != ULLONG_MAX || errno || *end != L'!') return 18;
    if (wcstoull(L"-1!", &end, 10) != ULLONG_MAX || errno || *end != L'!') return 19;
    if (wcstoull(L"-18446744073709551616!", &end, 10) != ULLONG_MAX || errno != ERANGE || *end != L'!') return 20;
    if (wcstoll(bad, &end, 10) || end != bad) return 21;
    uselocale(LC_GLOBAL_LOCALE);
    freelocale(c);
    freelocale(de);
    return 0;
}
