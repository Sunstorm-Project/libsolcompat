#include <stdio.h>
#include <locale.h>
#include <langinfo.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <pthread.h>
#include <ctype.h>
#include <dlfcn.h>

static locale_t mixed;
static int german_items(void)
{
    char *expected[MAXSTRMSG+1] = {0};
    if (!setlocale(LC_ALL, "de")) return 1;
    void *libc = dlopen("/usr/lib/libc.so.1", RTLD_LAZY);
    char *(*native_info)(nl_item) = libc ? dlsym(libc, "nl_langinfo") : NULL;
    if (!native_info) return 1;
    for (int i = 1; i <= MAXSTRMSG; ++i)
        if (!(expected[i] = strdup(native_info(i)))) return 1;
    dlclose(libc);
    locale_t snapshot = duplocale(LC_GLOBAL_LOCALE);
    if (!snapshot || !setlocale(LC_ALL, "C")) return 1;
    int bad = 0;
    locale_t loc = newlocale(LC_ALL_MASK, "de", NULL);
    if (!loc) return 1;
    for (int i = 1; i <= MAXSTRMSG; ++i) {
        if (strcmp(expected[i], nl_langinfo_l(i, loc)) ||
            strcmp(expected[i], nl_langinfo_l(i, snapshot))) {
            printf("mismatched German langinfo item %d\n", i);
            bad = 1;
        }
        free(expected[i]);
    }
    freelocale(loc);
    freelocale(snapshot);
    return bad;
}

static void *other_thread(void *unused)
{
    (void)unused;
    if (uselocale(NULL) != LC_GLOBAL_LOCALE ||
        strcmp(localeconv()->decimal_point, ".") || strcmp(nl_langinfo(RADIXCHAR), "."))
        return (void *)1;
    return NULL;
}

static int selection(void)
{
    pthread_t thread;
    void *status;
    char *end;
    if (uselocale(mixed) != LC_GLOBAL_LOCALE || uselocale(NULL) != mixed) return 1;
    if (pthread_create(&thread, NULL, other_thread, NULL) || pthread_join(thread, &status))
        return 1;
    int bad = status != NULL || strcmp(setlocale(LC_NUMERIC,NULL), "C") ||
        strcmp(nl_langinfo(RADIXCHAR), ",") || strcmp(localeconv()->decimal_point, ",") ||
        strcmp(nl_langinfo(MON_3), "March") || strtold("1,25!", &end) != 1.25L || *end != '!';
    if (uselocale(LC_GLOBAL_LOCALE) != mixed || uselocale(NULL) != LC_GLOBAL_LOCALE ||
        strcmp(localeconv()->decimal_point, ".")) bad = 1;
    return bad;
}

int main(void)
{
    int info = german_items();
    mixed = newlocale(LC_NUMERIC_MASK, "de", NULL);
    if (!mixed) return 1;
    int threads = selection();
    locale_t copy = duplocale(mixed);
    if (!copy) return 1;
    errno = 0;
    locale_t changed = newlocale(LC_TIME_MASK, "no_such_locale_0123", copy);
    int missing = changed || errno != ENOENT;
    if (!changed) {
        missing |= strcmp(nl_langinfo_l(RADIXCHAR,copy), ",") != 0;
        freelocale(copy);
    } else freelocale(changed);
    errno = 0;
    changed = newlocale(~LC_ALL_MASK, "C", NULL);
    int invalid = changed || errno != EINVAL;
    if (changed) freelocale(changed);
    freelocale(mixed);
    printf("data %d, thread selection %d, failed replacement %d, invalid mask %d\n",
           info, threads, missing, invalid);
    return info || threads || missing || invalid;
}
