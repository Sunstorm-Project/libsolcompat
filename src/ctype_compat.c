/*
 * ctype_compat.c -- C99/POSIX ctype functions missing from Solaris 7
 *
 * isblank() — C99
 * iswblank() — POSIX.1-2001 wide-char predicate
 * *_l() locale variants — POSIX.1-2008
 *
 * Part of libsolcompat
 */

#include <ctype.h>
#include <limits.h>
#include "locale_impl.h"
#include <wchar.h>
#include <wctype.h>

/* Negative values other than EOF are outside the ctype contract. */
static int has_class(int c, locale_t loc, unsigned mask)
{
    return (unsigned)c <= UCHAR_MAX && (solcompat_locale_ctype(loc)->mask[c] & mask);
}

int isalnum_l(int c, locale_t loc) { return has_class(c, loc, _ISALNUM); }
int isalpha_l(int c, locale_t loc) { return has_class(c, loc, _ISALPHA); }
int isblank_l(int c, locale_t loc) { return has_class(c, loc, _ISBLANK); }
int iscntrl_l(int c, locale_t loc) { return has_class(c, loc, _ISCNTRL); }
int isdigit_l(int c, locale_t loc) { return has_class(c, loc, _ISDIGIT); }
int isgraph_l(int c, locale_t loc) { return has_class(c, loc, _ISGRAPH); }
int islower_l(int c, locale_t loc) { return has_class(c, loc, _ISLOWER); }
int isprint_l(int c, locale_t loc) { return has_class(c, loc, _ISPRINT); }
int ispunct_l(int c, locale_t loc) { return has_class(c, loc, _ISPUNCT); }
int isspace_l(int c, locale_t loc) { return has_class(c, loc, _ISSPACE); }
int isupper_l(int c, locale_t loc) { return has_class(c, loc, _ISUPPER); }
int isxdigit_l(int c, locale_t loc) { return has_class(c, loc, _ISXDIGIT); }

int tolower_l(int c, locale_t loc)
{
    return (unsigned)c <= UCHAR_MAX ? solcompat_locale_ctype(loc)->lower[c] : c;
}

int toupper_l(int c, locale_t loc)
{
    return (unsigned)c <= UCHAR_MAX ? solcompat_locale_ctype(loc)->upper[c] : c;
}

static int wide_class(wint_t wc, locale_t loc, unsigned mask)
{
    _LC_ctype_t *table = solcompat_locale_ctype(loc);
    if (builtin_category(loc))
        return (unsigned long)wc <= (unsigned long)table->max_wc && (table->mask[wc] & mask);
    return METHOD(table, iswctype)(table, wc, mask);
}

#define WIDE_CLASS(name, mask) \
    int name##_l(wint_t wc, locale_t loc) { return wide_class(wc, loc, mask); }

WIDE_CLASS(iswalnum, _ISALNUM)
WIDE_CLASS(iswalpha, _ISALPHA)
WIDE_CLASS(iswblank, _ISBLANK)
WIDE_CLASS(iswcntrl, _ISCNTRL)
WIDE_CLASS(iswdigit, _ISDIGIT)
WIDE_CLASS(iswgraph, _ISGRAPH)
WIDE_CLASS(iswlower, _ISLOWER)
WIDE_CLASS(iswprint, _ISPRINT)
WIDE_CLASS(iswpunct, _ISPUNCT)
WIDE_CLASS(iswspace, _ISSPACE)
WIDE_CLASS(iswupper, _ISUPPER)
WIDE_CLASS(iswxdigit, _ISXDIGIT)

wint_t towlower_l(wint_t wc, locale_t loc)
{
    _LC_ctype_t *table = solcompat_locale_ctype(loc);
    if (builtin_category(loc))
        return (unsigned long)wc <= (unsigned long)table->max_lower ? (wint_t)table->lower[wc] : wc;
    return METHOD(table, towlower)(table, wc);
}

wint_t towupper_l(wint_t wc, locale_t loc)
{
    _LC_ctype_t *table = solcompat_locale_ctype(loc);
    if (builtin_category(loc))
        return (unsigned long)wc <= (unsigned long)table->max_upper ? (wint_t)table->upper[wc] : wc;
    return METHOD(table, towupper)(table, wc);
}

#define CURRENT_LOCALE(name, result, input) \
    result (name)(input c) { return name##_l(c, uselocale(NULL)); }

CURRENT_LOCALE(isalnum, int, int)
CURRENT_LOCALE(isalpha, int, int)
CURRENT_LOCALE(isblank, int, int)
CURRENT_LOCALE(iscntrl, int, int)
CURRENT_LOCALE(isdigit, int, int)
CURRENT_LOCALE(isgraph, int, int)
CURRENT_LOCALE(islower, int, int)
CURRENT_LOCALE(isprint, int, int)
CURRENT_LOCALE(ispunct, int, int)
CURRENT_LOCALE(isspace, int, int)
CURRENT_LOCALE(isupper, int, int)
CURRENT_LOCALE(isxdigit, int, int)
CURRENT_LOCALE(toupper, int, int)
CURRENT_LOCALE(tolower, int, int)
CURRENT_LOCALE(iswalnum, int, wint_t)
CURRENT_LOCALE(iswalpha, int, wint_t)
CURRENT_LOCALE(iswblank, int, wint_t)
CURRENT_LOCALE(iswcntrl, int, wint_t)
CURRENT_LOCALE(iswdigit, int, wint_t)
CURRENT_LOCALE(iswgraph, int, wint_t)
CURRENT_LOCALE(iswlower, int, wint_t)
CURRENT_LOCALE(iswprint, int, wint_t)
CURRENT_LOCALE(iswpunct, int, wint_t)
CURRENT_LOCALE(iswspace, int, wint_t)
CURRENT_LOCALE(iswupper, int, wint_t)
CURRENT_LOCALE(iswxdigit, int, wint_t)
CURRENT_LOCALE(towupper, wint_t, wint_t)
CURRENT_LOCALE(towlower, wint_t, wint_t)
