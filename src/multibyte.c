/* Solaris LC_CTYPE methods operate on the selected native character map. */
#include <locale.h>
#include <wchar.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>
#include <errno.h>
#include <iconv.h>
#include <uchar.h>
#include <pthread.h>
#include <thread.h>
#include "locale_impl.h"

static _LC_charmap_t *charmap(void)
{
    locale_t loc = uselocale(NULL);
    if (!loc || loc == LC_GLOBAL_LOCALE) return __lc_charmap;
    return loc->categories[LC_CTYPE].data->lc_charmap;
}

size_t solcompat_mb_cur_max(void)
{
    return charmap()->cm_mb_cur_max;
}

/* Each restartable function owns an independent state when the caller
 * supplies none. Solaris libc's thread stubs do not allocate a key. */
enum conversion { MB_LENGTH, MB_DECODE, MB_ENCODE, MB_DECODE_STRING,
    MB_ENCODE_STRING, MB_NARROW_STRING, MB_WIDE_STRING, MB_DECODE16,
    MB_ENCODE16, MB_DECODE32, MB_ENCODE32, MB_STATE_COUNT };
struct states { mbstate_t state[MB_STATE_COUNT]; };
static struct states initial;
static pthread_key_t states_key;
static pthread_once_t states_once = PTHREAD_ONCE_INIT;
static int key_error;
#pragma weak _getfp

static void create_key(void)
{
    key_error = pthread_key_create(&states_key, free);
}

static mbstate_t *implicit_state(enum conversion index)
{
    if (!_getfp || thr_main() == 1) return &initial.state[index];
    int error = pthread_once(&states_once, create_key);
    if (!error) error = key_error;
    if (error) { errno = error; return NULL; }
    struct states *states = pthread_getspecific(states_key);
    if (!states) {
        states = calloc(1, sizeof(*states));
        if (!states) return NULL;
        error = pthread_setspecific(states_key, states);
        if (error) { free(states); errno = error; return NULL; }
    }
    return &states->state[index];
}

int mblen(const char *s, size_t n)
{
    _LC_charmap_t *map = charmap();
    return METHOD(map, mblen)(map, s, n);
}

int mbtowc(wchar_t *dst, const char *s, size_t n)
{
    _LC_charmap_t *map = charmap();
    return METHOD(map, mbtowc)(map, dst, s, n);
}

int wctomb(char *dst, wchar_t wc)
{
    _LC_charmap_t *map = charmap();
    return METHOD(map, wctomb)(map, dst, wc);
}

size_t mbstowcs(wchar_t *dst, const char *src, size_t n)
{
    _LC_charmap_t *map = charmap();
    return METHOD(map, mbstowcs)(map, dst, src, n);
}

size_t wcstombs(char *dst, const wchar_t *src, size_t n)
{
    _LC_charmap_t *map = charmap();
    return METHOD(map, wcstombs)(map, dst, src, n);
}

wint_t btowc(int c)
{
    _LC_charmap_t *map = charmap();
    return METHOD(map, btowc)(map, c);
}

int wctob(wint_t wc)
{
    _LC_charmap_t *map = charmap();
    return METHOD(map, wctob)(map, wc);
}

int wcwidth(wchar_t wc)
{
    _LC_charmap_t *map = charmap();
    return METHOD(map, wcwidth)(map, wc);
}

int wcswidth(const wchar_t *s, size_t n)
{
    _LC_charmap_t *map = charmap();
    return METHOD(map, wcswidth)(map, s, n);
}

/* Solaris 7 ILP32 reserves six words for mbstate_t. Native conversion
 * uses at most the first five. Keep the UTF-16 continuation in the
 * reserved final word so copying an mbstate_t also copies the surrogate. */
static unsigned int pending(const mbstate_t *state)
{
    unsigned int value;
    memcpy(&value, (const char *)state + sizeof(*state) - sizeof(value), sizeof(value));
    return value;
}

static void set_pending(mbstate_t *state, unsigned int value)
{
    memcpy((char *)state + sizeof(*state) - sizeof(value), &value, sizeof(value));
}

int mbsinit(const mbstate_t *state)
{
    if (state && (pending(state) & 0xfffff800U) == 0xd800U) return 0;
    _LC_charmap_t *map = charmap();
    return METHOD(map, mbsinit)(map, state);
}

/* Solaris' UTF-8 restart method mishandles input split more than once
 * and counts saved bytes in the result. Assemble one character using
 * libc's mbstate accessors, then let the selected map decode it. */
static size_t decode(_LC_charmap_t *map, wchar_t *dst, const char *src,
                     size_t n, mbstate_t *state)
{
    if (!src) { src = ""; n = 1; dst = NULL; }
    /* Some Solaris methods reject a NULL wide destination for a complete
     * multibyte character, even when only its length is requested. */
    wchar_t ignored;
    if (!dst) dst = &ignored;
    if (!n) return (size_t)-2;
    size_t saved = (unsigned char)__mbst_get_nconsumed(state);
    if (strcmp(map->cm_csname, "UTF-8") != 0) {
        size_t used = METHOD(map, mbrtowc)(map, dst, src, n, state);
        if (saved && used != (size_t)-1 && used != (size_t)-2 && used > n)
            used -= saved;
        return used;
    }

    char bytes[8] = {0};
    if (saved > 5 || __mbst_get_consumed_array(state, bytes, 0, saved)) {
        errno = EILSEQ;
        return (size_t)-1;
    }
    unsigned char lead = (unsigned char)(saved ? bytes[0] : *src);
    if (lead < 0x80) return METHOD(map, mbrtowc)(map, dst, src, 1, state);
    size_t width = lead < 0xe0 ? 2 : lead < 0xf0 ? 3 : lead < 0xf8 ? 4 :
                   lead < 0xfc ? 5 : 6;
    if (lead < 0xc2 || lead > 0xfd || saved >= width) {
        errno = EILSEQ;
        return (size_t)-1;
    }
    size_t take = width - saved;
    if (take > n) take = n;
    memcpy(bytes + saved, src, take);
    for (size_t i = saved ? saved : 1; i < saved + take; ++i) {
        if (((unsigned char)bytes[i] & 0xc0) != 0x80) {
            errno = EILSEQ;
            return (size_t)-1;
        }
    }
    if (saved + take < width) {
        __mbst_set_consumed_array(state, bytes, 0, saved + take);
        __mbst_set_nconsumed(state, (char)(saved + take));
        return (size_t)-2;
    }
    __mbst_set_nconsumed(state, 0);
    size_t used = METHOD(map, mbrtowc)(map, dst, bytes, width, state);
    return used == width ? take : used;
}

size_t mbrlen(const char *s, size_t n, mbstate_t *state)
{
    if (!state && !(state = implicit_state(MB_LENGTH))) return (size_t)-1;
    _LC_charmap_t *map = charmap();
    return decode(map, NULL, s, n, state);
}

size_t mbrtowc(wchar_t *dst, const char *s, size_t n, mbstate_t *state)
{
    if (!state && !(state = implicit_state(MB_DECODE))) return (size_t)-1;
    _LC_charmap_t *map = charmap();
    return decode(map, dst, s, n, state);
}

size_t wcrtomb(char *dst, wchar_t wc, mbstate_t *state)
{
    if (!state && !(state = implicit_state(MB_ENCODE))) return (size_t)-1;
    _LC_charmap_t *map = charmap();
    char ignored[MB_LEN_MAX + 1];
    return METHOD(map, wcrtomb)(map, dst ? dst : ignored, dst ? wc : 0, state);
}

size_t mbsrtowcs(wchar_t *dst, const char **src, size_t n, mbstate_t *state)
{
    if (!state && !(state = implicit_state(MB_DECODE_STRING))) return (size_t)-1;
    _LC_charmap_t *map = charmap();
    if (METHOD(map, mbsinit)(map, state))
        return METHOD(map, mbsrtowcs)(map, dst, src, n, state);
    return mbsnrtowcs(dst, src, strlen(*src) + 1, n, state);
}

size_t wcsrtombs(char *dst, const wchar_t **src, size_t n, mbstate_t *state)
{
    if (!state && !(state = implicit_state(MB_ENCODE_STRING))) return (size_t)-1;
    _LC_charmap_t *map = charmap();
    return METHOD(map, wcsrtombs)(map, dst, src, n, state);
}

/* A size query converts a private copy of the state and leaves *src alone. */
size_t
mbsnrtowcs(wchar_t *dst, const char **src, size_t bytes, size_t limit,
          mbstate_t *state)
{
    mbstate_t copy;
    const char *p = *src;
    size_t count = 0;
    if (!state && !(state = implicit_state(MB_NARROW_STRING))) return (size_t)-1;
    if (!dst) {
        copy = *state;
        state = &copy;
    }
    while (bytes && (!dst || count < limit)) {
        wchar_t wc;
        size_t n = mbrtowc(&wc, p, bytes, state);
        if (n == (size_t)-1) {
            if (dst) *src = p;
            return n;
        }
        if (n == (size_t)-2) {
            p += bytes;
            break;
        }
        if (dst) dst[count] = wc;
        if (!n) {
            p = NULL;
            break;
        }
        p += n;
        bytes -= n;
        ++count;
    }
    if (dst) *src = p;
    return count;
}

size_t
wcsnrtombs(char *dst, const wchar_t **src, size_t chars, size_t limit,
          mbstate_t *state)
{
    mbstate_t copy;
    const wchar_t *p = *src;
    size_t count = 0;
    if (!state && !(state = implicit_state(MB_WIDE_STRING))) return (size_t)-1;
    if (!dst) {
        copy = *state;
        state = &copy;
    }
    while (chars && (!dst || count < limit)) {
        char bytes[MB_LEN_MAX];
        mbstate_t next = *state;
        size_t n = wcrtomb(bytes, *p, &next);
        if (n == (size_t)-1) {
            if (dst) *src = p;
            return n;
        }
        if (dst && n > limit - count) break;
        if (dst) memcpy(dst + count, bytes, n);
        *state = next;
        count += n;
        if (!*p) {
            --count;  /* Exclude the terminating byte, retaining any shift bytes. */
            p = NULL;
            break;
        }
        ++p;
        --chars;
    }
    if (dst) *src = p;
    return count;
}
static size_t encoding_error(void)
{
    errno = EILSEQ;
    return (size_t)-1;
}

static int scalar(char32_t value)
{
    return value <= 0x10ffff && !(value >= 0xd800 && value <= 0xdfff);
}

#include "single_byte_codesets.h"

/* Solaris locale packages can be installed without the iconv modules. */
static const unsigned short *single_byte_map(const char *name)
{
    for (size_t i = 0; i < sizeof(single_byte_maps) / sizeof(single_byte_maps[0]); ++i)
        if (!strcmp(name, single_byte_maps[i].name)) return single_byte_maps[i].high;
    return NULL;
}

/* Solaris provides UTF-8 iconv modules for its legacy character maps.
 * Reject lossy substitutions as well as invalid or incomplete input. */
static size_t transcode(const char *from, const char *to, const char *src,
                        size_t length, char *dst, size_t capacity)
{
    iconv_t cd = iconv_open(to, from);
    if (cd == (iconv_t)-1) return (size_t)-1;
    size_t available = capacity;
    size_t rc = iconv(cd, &src, &length, &dst, &available);
    int error = errno;
    iconv_close(cd);
    if (rc == (size_t)-1) {
        errno = error == EINVAL ? EILSEQ : error;
        return (size_t)-1;
    }
    if (rc || length) return encoding_error();
    return capacity - available;
}

static size_t to_utf8(char32_t value, char bytes[4])
{
    size_t n = value < 0x80 ? 1 : value < 0x800 ? 2 : value < 0x10000 ? 3 : 4;
    static const unsigned char lead[] = {0, 0, 0xc0, 0xe0, 0xf0};
    for (size_t i = n - 1; i > 0; --i) {
        bytes[i] = (char)(0x80 | (value & 0x3f));
        value >>= 6;
    }
    bytes[0] = (char)(lead[n] | value);
    return n;
}

static int from_utf8(const char *bytes, size_t n, char32_t *value)
{
    /* iconv supplied a single valid character. Check its width and
     * scalar range, including the longer historical Solaris UTF-8 forms. */
    if (!n || n > 4) return -1;
    unsigned char lead = (unsigned char)bytes[0];
    size_t width = lead < 0x80 ? 1 : lead < 0xe0 ? 2 : lead < 0xf0 ? 3 : 4;
    static const unsigned char mask[] = {0, 0x7f, 0x1f, 0x0f, 7};
    if (width != n || (n > 1 && (lead < 0xc2 || lead > 0xf4))) return -1;
    char32_t cp = lead & mask[n];
    for (size_t i = 1; i < n; ++i) {
        unsigned char next = (unsigned char)bytes[i];
        if ((next & 0xc0) != 0x80) return -1;
        cp = (cp << 6) | (next & 0x3f);
    }
    if (!scalar(cp) || (n == 3 && cp < 0x800) || (n == 4 && cp < 0x10000)) return -1;
    *value = cp;
    return 0;
}

static size_t decode_scalar(char32_t *dst, const char *src, size_t n, mbstate_t *state)
{
    _LC_charmap_t *map = charmap();
    wchar_t wc = 0;
    size_t count = decode(map, &wc, src, n, state);
    if (count == (size_t)-1 || count == (size_t)-2) return count;
    char32_t cp = (char32_t)wc;
    if (map->cm_pc_type != _PC_UCS4 && cp >= 0x80) {
        mbstate_t initial_state = {0};
        char local[MB_LEN_MAX], utf8[8];
        size_t bytes = METHOD(map, wcrtomb)(map, local, wc, &initial_state);
        if (bytes == (size_t)-1) return bytes;
        const unsigned short *high = single_byte_map(map->cm_csname);
        if (high) {
            unsigned char byte = (unsigned char)local[0];
            if (bytes != 1) return encoding_error();
            cp = byte < 0x80 ? byte : high[byte - 0x80];
            if (cp == 0xffff) return encoding_error();
        } else {
            bytes = transcode(map->cm_csname, "UTF-8", local, bytes, utf8, sizeof(utf8));
            if (bytes == (size_t)-1) return bytes;
            if (from_utf8(utf8, bytes, &cp)) return encoding_error();
        }
    }
    if (!scalar(cp)) return encoding_error();
    if (dst) *dst = cp;
    return count;
}

static size_t encode_scalar(char *dst, char32_t cp, mbstate_t *state)
{
    if (!scalar(cp)) return encoding_error();
    _LC_charmap_t *map = charmap();
    wchar_t wc = (wchar_t)cp;
    if (map->cm_pc_type != _PC_UCS4 && cp >= 0x80) {
        mbstate_t initial_state = {0};
        char utf8[4], local[MB_LEN_MAX];
        size_t bytes;
        const unsigned short *high = single_byte_map(map->cm_csname);
        if (high) {
            unsigned i = 0;
            while (i < 128 && high[i] != cp) ++i;
            if (i == 128 || cp == 0xffff) return encoding_error();
            local[0] = (char)(0x80 + i);
            bytes = 1;
        } else {
            bytes = to_utf8(cp, utf8);
            bytes = transcode("UTF-8", map->cm_csname, utf8, bytes, local, sizeof(local));
            if (bytes == (size_t)-1) return bytes;
        }
        if (METHOD(map, mbrtowc)(map, &wc, local, bytes, &initial_state) != bytes)
            return encoding_error();
    }
    char ignored[MB_LEN_MAX + 1];
    return METHOD(map, wcrtomb)(map, dst ? dst : ignored, dst ? wc : 0, state);
}

size_t mbrtoc32(char32_t *dst, const char *src, size_t n, mbstate_t *state)
{
    if (!state && !(state = implicit_state(MB_DECODE32))) return (size_t)-1;
    return src ? decode_scalar(dst, src, n, state) : decode_scalar(NULL, "", 1, state);
}

size_t c32rtomb(char *dst, char32_t value, mbstate_t *state)
{
    if (!state && !(state = implicit_state(MB_ENCODE32))) return (size_t)-1;
    return encode_scalar(dst, dst ? value : 0, state);
}

size_t mbrtoc16(char16_t *dst, const char *src, size_t n, mbstate_t *state)
{
    if (!state && !(state = implicit_state(MB_DECODE16))) return (size_t)-1;
    unsigned int low = pending(state);
    if (low >= 0xdc00 && low <= 0xdfff) {
        if (src && dst) *dst = (char16_t)low;
        set_pending(state, 0);
        return (size_t)-3;
    }
    char32_t cp;
    size_t count = src ? decode_scalar(&cp, src, n, state) : decode_scalar(&cp, "", 1, state);
    if (count == (size_t)-1 || count == (size_t)-2) return count;
    if (cp > 0xffff) {
        cp -= 0x10000;
        set_pending(state, 0xdc00 + (cp & 0x3ff));
        cp = 0xd800 + (cp >> 10);
    }
    if (src && dst) *dst = (char16_t)cp;
    return count;
}

size_t c16rtomb(char *dst, char16_t value, mbstate_t *state)
{
    if (!state && !(state = implicit_state(MB_ENCODE16))) return (size_t)-1;
    if (!dst) value = 0;
    unsigned int high = pending(state);
    if (high >= 0xd800 && high <= 0xdbff) {
        set_pending(state, 0);
        if (value < 0xdc00 || value > 0xdfff) return encoding_error();
        return encode_scalar(dst, 0x10000 + ((high - 0xd800) << 10) + value - 0xdc00, state);
    }
    if (value >= 0xd800 && value <= 0xdbff) {
        set_pending(state, value);
        return 0;
    }
    return encode_scalar(dst, value, state);
}
