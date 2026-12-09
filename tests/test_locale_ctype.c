#include <stdio.h>
#include <locale.h>
#include <ctype.h>
#include <wctype.h>
#include <dlfcn.h>
#include <string.h>

struct predicate {
    const char *name;
    int (*localized)(int, locale_t);
};
#define CHECK(name) { #name, name##_l }
static const struct predicate checks[] = {
    CHECK(isalnum), CHECK(isalpha), CHECK(iscntrl), CHECK(isdigit), CHECK(isgraph),
    CHECK(islower), CHECK(isprint), CHECK(ispunct), CHECK(isspace), CHECK(isupper),
    CHECK(isxdigit), CHECK(tolower), CHECK(toupper)
};

static int compare(const char *name, void *libc)
{
    locale_t loc = newlocale(LC_CTYPE_MASK, name, NULL);
    int expected[257], bad = 0;
    if (!loc) return 1;
    for (size_t k = 0; k < sizeof(checks)/sizeof(checks[0]); ++k) {
        int (*native)(int) = dlsym(libc, checks[k].name);
        if (!native || !setlocale(LC_CTYPE,name)) return 1;
        for (int c = -1; c < 256; ++c) expected[c+1] = native(c);
        if (!setlocale(LC_CTYPE, strcmp(name,"C") ? "C" : "de")) return 1;
        for (int c = -1; c < 256; ++c) {
            int result = checks[k].localized(c, loc);
            if (checks[k].name[0] == 'i' ? !!result != !!expected[c+1] : result != expected[c+1])
                ++bad;
        }
    }
    freelocale(loc);
    printf("%s: %d mismatched byte classifications or conversions\n", name, bad);
    return bad != 0;
}
int main(void)
{
    void *libc = dlopen("/usr/lib/libc.so.1", RTLD_NOW);
    if (!libc) return 1;
    int bad = compare("C",libc) | compare("de",libc);
    if (setlocale(LC_CTYPE,"th")) bad |= compare("th",libc);
    dlclose(libc);
    return bad;
}
