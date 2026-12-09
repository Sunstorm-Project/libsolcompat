#include <errno.h>
#include <float.h>
#include <limits.h>
#include <locale.h>
#include <stdlib.h>
#include <xlocale.h>

int main(void)
{
    locale_t c = newlocale(LC_ALL_MASK, "C", NULL);
    locale_t de = newlocale(LC_NUMERIC_MASK, "de", NULL);
    const char *invalid = "  +!";
    char *end;
    if (!c || !de || !uselocale(de)) return 1;
    if (strtod("13,25!", &end) != 13.25 || *end != '!') return 2;
    if (strtof_l("  -0x1.8p1!", &end, c) != -3 || *end != '!') return 3;
    if (strtod_l("13,25!", &end, c) != 13 || *end != ',') return 4;
    if (strtold_l("  +1,25e1!", &end, de) != 12.5L || *end != '!') return 5;
    if (strtol_l(invalid, &end, 0, c) || end != invalid) return 6;
    if (strtoul_l(" 0xff!", &end, 0, de) != 255 || *end != '!') return 7;
    if (strtoll_l(" -8000000000000000!", &end, 16, de) != LLONG_MIN || *end != '!') return 8;
    errno = 0;
    if (strtoull_l("18446744073709551616!", &end, 10, c) != ULLONG_MAX ||
        *end != '!' || errno != ERANGE) return 9;
    if (strtod_l("0x1.fffffffffffffp1023!", &end, c) != DBL_MAX || *end != '!') return 10;
    if (uselocale(LC_GLOBAL_LOCALE) != de) return 11;
    freelocale(de);
    freelocale(c);
    return 0;
}
