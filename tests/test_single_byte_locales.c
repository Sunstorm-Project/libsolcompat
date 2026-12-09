#include <errno.h>
#include <langinfo.h>
#include <locale.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <uchar.h>

static int check(const char *name, const char *codeset, uint32_t expected)
{
    locale_t locale = newlocale(LC_CTYPE_MASK, name, NULL);
    if (!locale) { perror(name); return 1; }
    locale_t previous = uselocale(locale);
    int bad = !previous || strcmp(nl_langinfo_l(CODESET, locale), codeset);
    uint32_t hash = 2166136261U;
    for (unsigned i = 0; i <= 255 && !bad; ++i) {
        char input = (char)i, output[16];
        mbstate_t state = {0};
        char32_t cp;
        errno = 0;
        size_t n = mbrtoc32(&cp, &input, 1, &state);
        if (n == (size_t)-1) {
            if (errno != EILSEQ) bad = 1;
            cp = UINT32_MAX;
        } else if (n != (i != 0) || c32rtomb(output, cp, &state) != 1 ||
                   output[0] != input) {
            bad = 1;
        }
        hash = (hash ^ (uint32_t)cp) * 16777619U;
        if (bad) printf("%s conversion failed at byte %02x\n", name, i);
    }
    if (previous) uselocale(previous);
    freelocale(locale);
    if (hash != expected) {
        printf("%s mapping hash %08lx, expected %08lx\n", name,
               (unsigned long)hash, (unsigned long)expected);
        bad = 1;
    }
    return bad;
}

int main(void)
{
    /* Digests cover every decoded scalar, including unassigned bytes.
     * Greek and Hebrew use the Solaris 7 revisions of their code sets. */
    const struct {const char *name, *codeset; uint32_t digest;} cases[] = {
        {"C", "646", 0x3f6bf9c5U},
        {"de", "ISO8859-1", 0x90a458c5U},
        {"pl", "ISO8859-2", 0x070d570eU},
        {"ru", "ISO8859-5", 0x258d6261U},
        {"ar", "ISO8859-6", 0x9c3efc13U},
        {"el", "ISO8859-7", 0x3453e6bdU},
        {"el.sun_eu_greek", "sun_eu_greek", 0xedc18ce2U},
        {"he", "ISO8859-8", 0x02fdc474U},
        {"tr", "ISO8859-9", 0x87ffe0caU},
        {"lt", "ISO8859-13", 0xd20e6e4cU},
        {"de.ISO8859-15", "ISO8859-15", 0x25cb4d27U},
        {"ru.koi8-r", "KOI8-R", 0x415e04a9U},
    };
    int bad = 0, tested = 0;
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        if (!setlocale(LC_CTYPE, cases[i].name)) {
            printf("Native locale %s unavailable\n", cases[i].name);
            continue;
        }
        if (!setlocale(LC_CTYPE, "C")) return 1;
        ++tested;
        bad += check(cases[i].name, cases[i].codeset, cases[i].digest);
    }
    printf("Single-byte locale mappings: %d locales, %d failures\n", tested, bad);
    return bad != 0;
}
