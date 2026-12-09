/* Solaris 7 locale modules contain the category data prepared by localedef.
 * Read those tables without switching the libc process locale. */
#include <locale.h>
#include <langinfo.h>
#include "locale_impl.h"
#include <dlfcn.h>
#include <link.h>
#include <pthread.h>
#include <thread.h>
#include <limits.h>
#include <errno.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>
#include <time.h>
#include <monetary.h>
#include <stdarg.h>

static const char *const category_env[LC_ALL] = {
    [LC_CTYPE] = "LC_CTYPE", [LC_NUMERIC] = "LC_NUMERIC",
    [LC_TIME] = "LC_TIME", [LC_COLLATE] = "LC_COLLATE",
    [LC_MONETARY] = "LC_MONETARY", [LC_MESSAGES] = "LC_MESSAGES"
};

static pthread_mutex_t builtin_lock = PTHREAD_MUTEX_INITIALIZER;
static const _LC_locale_t *builtin;

static void __attribute__((constructor)) capture_builtin(void)
{
    const char *name = setlocale(LC_ALL, NULL);
    if (name && (!strcmp(name, "C") || !strcmp(name, "POSIX")))
        builtin = __lc_locale;
}

static const _LC_locale_t *builtin_locale(void)
{
    pthread_mutex_lock(&builtin_lock);
    if (!builtin) {
        /* A program can dlopen us after changing its process locale. Read
         * the pristine C tables from a separate link-map in that case. The
         * map stays alive with the tables. Never call its libc functions. */
        void *map = dlmopen(LM_ID_NEWLM, "/usr/lib/libmapmalloc.so.1", RTLD_NOW | RTLD_LOCAL);
        if (map) {
            const _LC_locale_t *const *slot = dlsym(map, "__lc_locale");
            if (slot) builtin = *slot;
            if (!builtin) dlclose(map);
        }
    }
    pthread_mutex_unlock(&builtin_lock);
    return builtin;
}

static int load_category(struct category *cat, const char *name)
{
    if (!strcmp(name, "C") || !strcmp(name, "POSIX")) {
        cat->data = builtin_locale();
    } else {
        char path[PATH_MAX];
        if (strchr(name, '/') || !strcmp(name, ".") || !strcmp(name, "..") ||
            snprintf(path, sizeof(path),
            "/usr/lib/locale/%s/%s.so.2", name, name) >= sizeof(path))
            return ENOENT;
        cat->module = dlopen(path, RTLD_NOW | RTLD_LOCAL);
        if (!cat->module) return ENOENT;
        _LC_locale_t *(*instantiate)(void) = dlsym(cat->module, "instantiate");
        if (instantiate) cat->data = instantiate();
    }
    if (!cat->data || cat->data->core.hdr.magic != _LC_MAGIC ||
        cat->data->core.hdr.major_ver != _LC_VERSION_MAJOR ||
        cat->data->core.hdr.type_id != _LC_LOCALE)
        return EINVAL;
    cat->name = strdup(name);
    return cat->name ? 0 : ENOMEM;
}

void freelocale(locale_t loc)
{
    if (!loc || loc == LC_GLOBAL_LOCALE) return;
    for (int i = 0; i < LC_ALL; ++i) {
        if (loc->categories[i].module) dlclose(loc->categories[i].module);
        free(loc->categories[i].name);
    }
    free(loc->currency);
    free(loc);
}

static const char *environment_name(int category)
{
    const char *name = getenv("LC_ALL");
    if (!name || !*name) name = getenv(category_env[category]);
    if (!name || !*name) name = getenv("LANG");
    return name && *name ? name : "C";
}

static locale_t build_locale(int mask, const char *name, locale_t base)
{
    locale_t loc = calloc(1, sizeof(*loc));
    if (!loc) return NULL;
    for (int i = 0; i < LC_ALL; ++i) {
        const char *selected = "C";
        if (mask & (1 << i)) selected = *name ? name : environment_name(i);
        else if (base == LC_GLOBAL_LOCALE) selected = setlocale(i, NULL);
        else if (base) selected = base->categories[i].name;
        int error = selected ? load_category(&loc->categories[i], selected) : EINVAL;
        if (error) {
            freelocale(loc);
            errno = error;
            return NULL;
        }
    }
    loc->conventions = *loc->categories[LC_MONETARY].data->nl_lconv;
    const struct lconv *numeric = loc->categories[LC_NUMERIC].data->nl_lconv;
    loc->conventions.decimal_point = numeric->decimal_point;
    loc->conventions.thousands_sep = numeric->thousands_sep;
    loc->conventions.grouping = numeric->grouping;
    const char *symbol = loc->conventions.currency_symbol;
    if (*symbol) {
        loc->currency = malloc(strlen(symbol) + 2);
        if (!loc->currency) { freelocale(loc); errno = ENOMEM; return NULL; }
        char position = loc->conventions.p_cs_precedes;
        loc->currency[0] = position == 1 ? '-' : position == 0 ? '+' : '.';
        strcpy(loc->currency + 1, symbol);
    }
    return loc;
}

locale_t newlocale(int mask, const char *name, locale_t base)
{
    if (!name || (mask & ~LC_ALL_MASK) || base == LC_GLOBAL_LOCALE) {
        errno = EINVAL;
        return NULL;
    }
    locale_t result = build_locale(mask, name, base);
    if (result) freelocale(base);
    return result;
}

locale_t duplocale(locale_t base)
{
    if (!base) { errno = EINVAL; return NULL; }
    return build_locale(0, NULL, base);
}

#pragma weak _getfp
static locale_t initial_locale = LC_GLOBAL_LOCALE;
static pthread_key_t selection;
static pthread_once_t selection_once = PTHREAD_ONCE_INIT;
static int key_error;

static void create_key(void)
{
    key_error = pthread_key_create(&selection, NULL);
}

locale_t uselocale(locale_t next)
{
    if (!_getfp) {
        locale_t old = initial_locale;
        if (next) initial_locale = next;
        return old;
    }
    int error = pthread_once(&selection_once, create_key);
    if (!error) error = key_error;
    if (error) { errno = error; return NULL; }
    locale_t old = pthread_getspecific(selection);
    if (!old) old = thr_main() == 1 ? initial_locale : LC_GLOBAL_LOCALE;
    if (next && (error = pthread_setspecific(selection, next)) != 0) {
        errno = error;
        return NULL;
    }
    return old;
}

struct lconv *localeconv(void)
{
    locale_t loc = uselocale(NULL);
    if (loc && loc != LC_GLOBAL_LOCALE) return &loc->conventions;
    return METHOD(__lc_locale, localeconv)(__lc_locale);
}

static int item_category(nl_item item)
{
    switch (item) {
    case RADIXCHAR: case THOUSEP: return LC_NUMERIC;
    case YESEXPR: case NOEXPR: case YESSTR: case NOSTR: return LC_MESSAGES;
    case CRNCYSTR: return LC_MONETARY;
    case CODESET: return LC_CTYPE;
    default: return LC_TIME;
    }
}

char *nl_langinfo_l(nl_item item, locale_t loc)
{
    if (!loc || loc == LC_GLOBAL_LOCALE)
        return METHOD(__lc_locale, nl_langinfo)(__lc_locale, item);
    if (item == CRNCYSTR) return loc->currency ? loc->currency : "";
    const _LC_locale_t *data = loc->categories[item_category(item)].data;
    if (item < 0 || item >= data->no_of_items || !data->nl_info[item]) return "";
    return data->nl_info[item];
}

char *nl_langinfo(nl_item item)
{
    return nl_langinfo_l(item, uselocale(NULL));
}

static _LC_collate_t *collation(locale_t loc)
{
    if (!loc || loc == LC_GLOBAL_LOCALE) return __lc_collate;
    return loc->categories[LC_COLLATE].data->lc_collate;
}

int strcoll_l(const char *left, const char *right, locale_t loc)
{
    _LC_collate_t *table = collation(loc);
    return METHOD(table, strcoll)(table, left, right);
}

size_t strxfrm_l(char *dst, const char *src, size_t size, locale_t loc)
{
    _LC_collate_t *table = collation(loc);
    return METHOD(table, strxfrm)(table, dst, src, size);
}

int wcscoll_l(const wchar_t *left, const wchar_t *right, locale_t loc)
{
    _LC_collate_t *table = collation(loc);
    return METHOD(table, wcscoll)(table, left, right);
}

size_t wcsxfrm_l(wchar_t *dst, const wchar_t *src, size_t size, locale_t loc)
{
    _LC_collate_t *table = collation(loc);
    return METHOD(table, wcsxfrm)(table, dst, src, size);
}

int strcoll(const char *left, const char *right)
{
    return strcoll_l(left, right, uselocale(NULL));
}

size_t strxfrm(char *dst, const char *src, size_t size)
{
    return strxfrm_l(dst, src, size, uselocale(NULL));
}

int wcscoll(const wchar_t *left, const wchar_t *right)
{
    return wcscoll_l(left, right, uselocale(NULL));
}

size_t wcsxfrm(wchar_t *dst, const wchar_t *src, size_t size)
{
    return wcsxfrm_l(dst, src, size, uselocale(NULL));
}

static _LC_time_t *time_category(void)
{
    locale_t loc = uselocale(NULL);
    if (!loc || loc == LC_GLOBAL_LOCALE) return __lc_time;
    return loc->categories[LC_TIME].data->lc_time;
}

size_t strftime(char *dst, size_t len, const char *format, const struct tm *tm)
{
    _LC_time_t *table = time_category();
    tzset();
    return METHOD(table, strftime)(table, dst, len, format ? format : "%c", tm);
}

char *strptime(const char *src, const char *format, struct tm *tm)
{
    _LC_time_t *table = time_category();
    return METHOD(table, strptime)(table, src, format, tm);
}

/* Solaris' original wcsftime takes a narrow format. Its XPG5 entry point
 * converts the wide format, then calls this symbol. */
size_t solaris_wcsftime(wchar_t *, size_t, const char *, const struct tm *)
    __asm__("wcsftime");
size_t solaris_wcsftime(wchar_t *dst, size_t len, const char *format,
                        const struct tm *tm)
{
    _LC_time_t *table = time_category();
    return METHOD(table, wcsftime)(table, dst, len, format, tm);
}

ssize_t strfmon(char *dst, size_t len, const char *format, ...)
{
    locale_t loc = uselocale(NULL);
    _LC_monetary_t *table = !loc || loc == LC_GLOBAL_LOCALE ? __lc_monetary :
        loc->categories[LC_MONETARY].data->lc_monetary;
    va_list args;
    va_start(args, format);
    ssize_t n = METHOD(table, strfmon)(table, dst, len, format, args);
    va_end(args);
    return n;
}
