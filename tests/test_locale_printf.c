#include <stdio.h>
#include <string.h>
#include <locale.h>

static int check(const char *expected, const char *format, double number)
{
    char formatted[64], short_buffer[4];
    int length = snprintf(formatted, sizeof(formatted), format, number);
    int short_length = snprintf(short_buffer, sizeof(short_buffer), format, number);
    if (length == (int)strlen(expected) && short_length == length &&
        strcmp(formatted,expected) == 0 &&
        strncmp(short_buffer,expected,sizeof(short_buffer)-1) == 0 &&
        (length < (int)sizeof(short_buffer) || short_buffer[3] == 0))
        return 0;
    printf("format %s produced [%s], expected [%s]\n",format,formatted,expected);
    return 1;
}
int main(void)
{
    locale_t de = newlocale(LC_NUMERIC_MASK,"de",NULL);
    if (!de) return 1;
    locale_t old = uselocale(de);
    if (!old) return 1;
    int bad = check("  +1,50","%+7.2f",1.5) |
        check("1,50e+00","%.2e",1.5) | check("1,5","%g",1.5) |
        check("0x1,8p+0","%a",1.5) | check("0X1,P+0","%#.0A",1.0) |
        check("0x1p+0","%.0a",1.0) | check("2","%.0f",2);
    uselocale(old);
    freelocale(de);
    return bad | check("1.50","%.2f",1.5);
}
