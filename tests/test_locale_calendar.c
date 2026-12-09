#include <locale.h>
#include <monetary.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <wchar.h>

struct sample {
    char date[100], money[100];
    wchar_t wide[100];
};

static int capture(struct sample *out, const struct tm *date)
{
    return strftime(out->date, 100, "%A %B", date) != 0 &&
        wcsftime(out->wide, 100, L"%A %B", date) != 0 &&
        strfmon(out->money, 100, "%n %i", 1234.50, -12.75) > 0;
}

int main(void)
{
    struct tm date = {0}, parsed = {0};
    struct sample plain, german, current;
    date.tm_year = 120;
    date.tm_mon = 9;
    date.tm_mday = 5;
    date.tm_wday = 1;
    if (!setlocale(LC_ALL, "de") || !capture(&german, &date) ||
        !setlocale(LC_ALL, "C") || !capture(&plain, &date) ||
        !strcmp(german.date, plain.date) || !strcmp(german.money, plain.money))
        return 1;
    locale_t time = newlocale(LC_TIME_MASK, "de", NULL);
    locale_t money = newlocale(LC_MONETARY_MASK, "de", NULL);
    if (!time || !money || !uselocale(time)) return 2;
    if (!capture(&current, &date)) return 3;
    if (strcmp(german.date, current.date)) return 4;
    if (wcscmp(german.wide, current.wide)) return 5;
    if (strcmp(plain.money, current.money)) return 6;
    char *end = strptime(current.date, "%A %B", &parsed);
    if (!end || *end || parsed.tm_mon != date.tm_mon ||
        parsed.tm_wday != date.tm_wday) return 7;
    if (!uselocale(money) || !capture(&current, &date)) return 8;
    if (strcmp(plain.date, current.date) || wcscmp(plain.wide, current.wide))
        return 9;
    if (strcmp(german.money, current.money)) return 10;
    uselocale(LC_GLOBAL_LOCALE);
    freelocale(time);
    freelocale(money);
    puts("Independent thread date and currency formats passed");
    return 0;
}
