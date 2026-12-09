#include <locale.h>
#include <stdlib.h>
#include <wchar.h>
#include <uchar.h>
#include <stdio.h>
#include <pthread.h>
#include <string.h>
#include <errno.h>

static int euro(void)
{
    char32_t cp = 0;
    char out[8];
    mbstate_t state = {0};
    if (mbrtoc32(&cp, "\244", 1, &state) != 1 || cp != 0x20ac) return 1;
    if (c32rtomb(out, cp, &state) != 1 || (unsigned char)out[0] != 0xa4) return 2;
    errno = 0;
    if (c32rtomb(out, 0x1f600, &state) != (size_t)-1 || errno != EILSEQ) return 3;
    return 0;
}

static int supplementary(void)
{
    const char grin[] = "\360\237\230\200";
    mbstate_t state = {0};
    char16_t unit;
    char bytes[8];
    if (mbrtoc16(&unit, grin, 2, &state) != (size_t)-2 || mbsinit(&state)) return 1;
    if (mbrtoc16(&unit, grin+2, 2, &state) != 2 || unit != 0xd83d || mbsinit(&state)) return 2;
    mbstate_t copied = state;
    if (mbrtoc16(&unit, "", 0, &copied) != (size_t)-3 || unit != 0xde00 ||
        !mbsinit(&copied)) return 3;
    unit = 123;
    if (mbrtoc16(&unit, NULL, 0, &state) != (size_t)-3 || unit != 123 ||
        !mbsinit(&state)) return 4;
    if (c16rtomb(bytes, 0xd83d, &state) != 0 || mbsinit(&state) ||
        c16rtomb(bytes, 0xde00, &state) != 4 || memcmp(bytes, grin, 4)) return 5;
    char32_t cp = 0;
    for (int i = 0; i < 3; ++i)
        if (mbrtoc32(&cp, grin+i, 1, &state) != (size_t)-2) return 10;
    if (mbrtoc32(&cp, grin+3, 1, &state) != 1 || cp != 0x1f600) return 11;
    const char16_t invalid[] = {0xd800, 'x', 0xdc00};
    for (int i = 0; i < 3; ++i) {
        memset(&state, 0, sizeof(state));
        if (i < 2 && c16rtomb(bytes, 0xd800, &state)) return 6;
        errno = 0;
        if (c16rtomb(bytes, invalid[i], &state) != (size_t)-1 || errno != EILSEQ) return 7;
    }
    memset(&state, 0, sizeof(state));
    if (c32rtomb(NULL, 0x110000, &state) != 1) return 8;
    errno = 0;
    if (c32rtomb(bytes, 0xd800, &state) != (size_t)-1 || errno != EILSEQ) return 9;
    return 0;
}

static void *convert_in_thread(void *arg)
{
    if (!uselocale((locale_t)arg)) return (void *)1;
    wchar_t wc;
    if (mbrtowc(&wc, "\303", 1, NULL) != (size_t)-2 ||
        mbrtowc(&wc, "\251", 1, NULL) != 1 || wc != 0xe9) return (void *)1;
    return NULL;
}

int main(void)
{
    /* Solaris installs language modules separately. Choose a UTF-8 module
     * accepted by native libc, then restore C for the per-thread checks. */
    const char *utf_name = "en_US.UTF-8";
    if (!setlocale(LC_CTYPE, utf_name)) {
        utf_name = "de.UTF-8";
        if (!setlocale(LC_CTYPE, utf_name)) {
            fputs("A native UTF-8 locale is required\n", stderr);
            return 1;
        }
    }
    if (!setlocale(LC_ALL, "C")) return 1;
    locale_t de = newlocale(LC_CTYPE_MASK, "de.ISO8859-15", NULL);
    locale_t utf = newlocale(LC_CTYPE_MASK, utf_name, NULL);
    if (!de || !utf || !uselocale(de)) {
        perror("select thread locale");
        return 1;
    }
    printf("Testing UTF-8 conversions with %s\n", utf_name);
    int rc = euro();
    if (rc) { printf("ISO 8859-15 case %d\n", rc); return 10+rc; }
    uselocale(utf);
    const char text[] = "a\342\202\254";
    const wchar_t expected[] = {L'a', 0x20ac, 0};
    const char *src = text;
    mbstate_t state = {0};
    wchar_t wide[4];
    char bytes[8];
    const wchar_t *wsrc = wide;
    if (MB_CUR_MAX < 4 || mbstowcs(wide,text,4)!=2 || wcscmp(wide,expected) ||
        wcstombs(bytes,wide,8)!=4 || strcmp(bytes,text)) return 21;
    if (mbrlen(text+1,1,NULL)!=(size_t)-2 || mbrlen(text+2,2,NULL)!=2) return 22;
    if (mbsrtowcs(wide,&src,4,&state)!=2 || src || wcscmp(wide,expected) ||
        wcsrtombs(bytes,&wsrc,8,&state)!=4 || wsrc || strcmp(bytes,text)) return 23;
    memset(&state, 0, sizeof(state));
    if (mbrtowc(wide,text+1,1,&state)!=(size_t)-2) return 25;
    src = text+2;
    if (mbsrtowcs(wide,&src,4,&state)!=1 || src || wide[0]!=0x20ac || wide[1]) return 26;
    if (btowc('A')!=L'A' || wctob(0x20ac)!=EOF || wcwidth(L'a')!=1 ||
        wcswidth(expected,1)!=1) return 24;
    pthread_t thread;
    void *result;
    if (mbrtowc(wide, text+1, 1, NULL) != (size_t)-2 ||
        pthread_create(&thread, NULL, convert_in_thread, utf) ||
        pthread_join(thread, &result) || result ||
        mbrtowc(wide, text+2, 2, NULL) != 2 || *wide != 0x20ac) return 27;
    rc = supplementary();
    if (rc) { printf("UTF-16 case %d\n", rc); return 30+rc; }
    uselocale(LC_GLOBAL_LOCALE);
    freelocale(utf); freelocale(de);
    puts("Thread encodings, restartable strings and Unicode conversions passed");
    return 0;
}
