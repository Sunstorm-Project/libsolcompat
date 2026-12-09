#ifndef SOLCOMPAT_LOCALE_IMPL_H
#define SOLCOMPAT_LOCALE_IMPL_H
#include <locale.h>
#include <sys/localedef.h>

struct category {
    char *name;
    void *module;
    const _LC_locale_t *data;
};

struct _sol_locale_s {
    struct category categories[LC_ALL];
    struct lconv conventions;
    char *currency;
};

static inline _LC_ctype_t *solcompat_locale_ctype(locale_t loc)
{
    if (!loc || loc == LC_GLOBAL_LOCALE) return __lc_ctype;
    return loc->categories[LC_CTYPE].data->lc_ctype;
}

static inline int builtin_category(locale_t loc)
{
    return loc && loc != LC_GLOBAL_LOCALE && !loc->categories[LC_CTYPE].module;
}
#endif
