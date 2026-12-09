/* Build as C and C++ against installed headers. In C++ the ordinary calls
 * go through the standard library's namespace. */
#ifdef __cplusplus
#include <cctype>
#include <cwctype>
#define STANDARD(name) std::name
#else
#define STANDARD(name) name
#endif
#include <ctype.h>
#include <wctype.h>
#include <locale.h>
#include <stdio.h>
#include <stdlib.h>

static wchar_t upper_wc, lower_wc;

static int check(locale_t selected, locale_t other, int german)
{
    if (!uselocale(selected)) return 1;
    /* Ä and ä are single-byte ISO 8859-1 characters in Solaris "de". */
    int lower = german ? 0xe4 : 0xc4;
    wint_t wide_lower = german ? lower_wc : upper_wc;
    wint_t other_wide_lower = german ? upper_wc : lower_wc;
    int other_lower = german ? 0xc4 : 0xe4;
    return !!STANDARD(isalpha)(0xc4) != german || STANDARD(tolower)(0xc4) != lower ||
           !!STANDARD(iswalpha)(upper_wc) != german || STANDARD(towlower)(upper_wc) != wide_lower ||
           !!iswalpha_l(upper_wc, other) == german || towlower_l(upper_wc,other) != other_wide_lower ||
           !!isalpha_l(0xc4, other) == german || tolower_l(0xc4,other) != other_lower;
}
int main(void)
{
    if (!setlocale(LC_CTYPE,"de") || mbtowc(&upper_wc,"\xc4",1) != 1 ||
        mbtowc(&lower_wc,"\xe4",1) != 1 || !setlocale(LC_CTYPE,"C"))
        return 1;
    locale_t c = newlocale(LC_ALL_MASK,"C",NULL), de = newlocale(LC_CTYPE_MASK,"de",NULL);
    if (!c || !de) return 1;
    int bad = check(de,c,1) + check(c,de,0);
    uselocale(LC_GLOBAL_LOCALE);
    freelocale(c);
    freelocale(de);
    printf("ordinary and explicit character locale mismatches: %d\n",bad);
    return bad != 0;
}
