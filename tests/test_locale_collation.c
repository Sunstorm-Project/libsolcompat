#include <locale.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>

/* Capture the target's process-locale results before selecting a thread
 * locale. Each comparison and transform must still match those tables. */
static const char *const words[] = {"Z", "a", "Apple", "apple", ""};
static const wchar_t *const wide[] = {L"Z", L"a", L"Apple", L"apple", L""};
enum { count = sizeof(words) / sizeof(words[0]), capacity = 256 };
struct reference {
    char keys[count][capacity];
    wchar_t wide_keys[count][capacity];
    size_t lengths[count], wide_lengths[count];
    int order[count][count], wide_order[count][count];
};

static int sign(int n) { return (n > 0) - (n < 0); }

static int capture(const char *locale, struct reference *ref)
{
    if (!setlocale(LC_ALL, locale)) return 1;
    for (int i = 0; i < count; ++i) {
        ref->lengths[i] = strxfrm(ref->keys[i], words[i], capacity);
        ref->wide_lengths[i] = wcsxfrm(ref->wide_keys[i], wide[i], capacity);
        if (ref->lengths[i] >= capacity || ref->wide_lengths[i] >= capacity) return 1;
        for (int j = 0; j < count; ++j) {
            ref->order[i][j] = sign(strcoll(words[i], words[j]));
            ref->wide_order[i][j] = sign(wcscoll(wide[i], wide[j]));
        }
    }
    return 0;
}

int main(void)
{
    struct reference c, de;
    if (capture("de", &de) || capture("C", &c) ||
        !memcmp(c.order, de.order, sizeof(c.order))) return 1;
    locale_t german = newlocale(LC_COLLATE_MASK, "de", NULL);
    locale_t plain = newlocale(LC_ALL_MASK, "C", NULL);
    if (!german || !plain || !uselocale(german)) return 2;
    for (int i = 0; i < count; ++i) {
        char key[capacity];
        wchar_t wide_key[capacity];
        if (strxfrm(key, words[i], capacity) != de.lengths[i] ||
            strcmp(key, de.keys[i]) ||
            wcsxfrm(wide_key, wide[i], capacity) != de.wide_lengths[i] ||
            wcscmp(wide_key, de.wide_keys[i])) return 3;
#ifndef SOLCOMPAT_BASELINE
        if (strxfrm_l(key, words[i], capacity, plain) != c.lengths[i] ||
            strcmp(key, c.keys[i]) ||
            wcsxfrm_l(wide_key, wide[i], capacity, plain) != c.wide_lengths[i] ||
            wcscmp(wide_key, c.wide_keys[i])) return 4;
#endif
        for (int j = 0; j < count; ++j) {
            if (sign(strcoll(words[i], words[j])) != de.order[i][j] ||
                sign(wcscoll(wide[i], wide[j])) != de.wide_order[i][j]) return 5;
#ifndef SOLCOMPAT_BASELINE
            if (sign(strcoll_l(words[i], words[j], plain)) != c.order[i][j] ||
                sign(wcscoll_l(wide[i], wide[j], plain)) != c.wide_order[i][j]) return 6;
#endif
        }
    }
    uselocale(LC_GLOBAL_LOCALE);
    freelocale(plain);
    freelocale(german);
    puts("C and German collation passed for narrow and wide strings");
    return 0;
}
