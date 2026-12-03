/*
 * memstream.c — fmemopen and open_memstream for Solaris 7
 *
 * fmemopen:
 *   Uses an unlinked tmpfile with a native FILE in the requested mode.
 *   Read modes are seeded from the caller buffer; write/append modes sync
 *   back on fflush/fclose. NULL buffers are allocated and owned internally.
 *
 * open_memstream:
 *   Same tmpfile + registry mechanism as fmemopen-write, but the buffer
 *   grows dynamically via malloc and the caller receives it via *ptr /
 *   *sizeloc.
 *
 * Threading:
 *   The registry is protected by a mutex.  fclose() on the same FILE*
 *   from two threads concurrently is undefined behaviour (same as libc).
 *
 * Link requirement:
 *   fclose/fflush interposition uses dlsym(RTLD_NEXT).  Callers must
 *   link with -ldl.
 */

#include <stdarg.h>   /* __gnuc_va_list used by Solaris 7 stdio.h prototypes */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <dlfcn.h>
#include <pthread.h>

/* Solaris FILE error flag, used to report delayed buffer-full errors. */
#include <stdio_impl.h>

/* Pointers to the real libc fclose/fflush, resolved once via RTLD_NEXT */
static int (*real_fclose)(FILE *) = NULL;
static int (*real_fflush)(FILE *) = NULL;

static pthread_mutex_t real_fns_lock = PTHREAD_MUTEX_INITIALIZER;
static void ensure_real_fns(void)
{
    /* Solaris 7 libc's pthread_once stub does not invoke its callback
     * without libpthread. Its mutex stubs are harmless in that single-
     * threaded case; with libpthread this also serializes lazy dlsym. */
    pthread_mutex_lock(&real_fns_lock);
    if (real_fclose == NULL)
        real_fclose = (int (*)(FILE *))dlsym(RTLD_NEXT, "fclose");
    if (real_fflush == NULL)
        real_fflush = (int (*)(FILE *))dlsym(RTLD_NEXT, "fflush");
    pthread_mutex_unlock(&real_fns_lock);
}

/* =========================================================================
 * Registry of active tmpfile-backed streams
 * ========================================================================= */

/*
 * If fixed_buf != NULL this is a fmemopen-write entry: on close the
 * written bytes are copied into fixed_buf (up to fixed_size bytes) and
 * NUL-terminated.
 *
 * If ptr != NULL this is an open_memstream entry: *ptr is updated to a
 * freshly malloc'd buffer containing all written bytes, *sizeloc is set
 * to the byte count.
 */
struct memstream_entry {
    FILE                   *fp;
    /* open_memstream fields */
    char                  **ptr;
    size_t                 *sizeloc;
    /* fmemopen-write fields */
    void                   *fixed_buf;
    size_t                  fixed_size;
    void                   *owned_buf;
    /* Read-only fmemopen has no copy-back destination. owned_buf, when
     * non-NULL, is released after the underlying native FILE is closed. */
    struct memstream_entry *next;
};

static struct memstream_entry *memstream_list       = NULL;
static pthread_mutex_t         memstream_list_mutex = PTHREAD_MUTEX_INITIALIZER;

static struct memstream_entry *
memstream_remove(FILE *fp)
{
    struct memstream_entry **pprev;
    struct memstream_entry  *entry;

    pthread_mutex_lock(&memstream_list_mutex);
    for (pprev = &memstream_list; *pprev != NULL; pprev = &(*pprev)->next) {
        if ((*pprev)->fp == fp) {
            entry  = *pprev;
            *pprev = entry->next;
            pthread_mutex_unlock(&memstream_list_mutex);
            return entry;
        }
    }
    pthread_mutex_unlock(&memstream_list_mutex);
    return NULL;
}

static struct memstream_entry *
memstream_find_locked(FILE *fp)
{
    struct memstream_entry *entry;
    for (entry = memstream_list; entry != NULL; entry = entry->next) {
        if (entry->fp == fp)
            return entry;
    }
    return NULL;
}

/* Read backing data without altering FILE mode, buffering or position.
 * pread also works for a write-only FILE: the tmpfile fd remains O_RDWR. */
static int read_prefix(FILE *fp, void *buf, size_t bytes)
{
    size_t got = 0;
    memset(buf, 0, bytes);
    while (got < bytes) {
        ssize_t n = pread(fileno(fp), (char *)buf + got, bytes - got, (off_t)got);
        if (n < 0 && errno == EINTR) continue;
        if (n < 0) return EOF;
        if (!n) break; /* Seek-created gaps publish as zero bytes. */
        got += (size_t)n;
    }
    return 0;
}
static int
memstream_sync(FILE *fp, struct memstream_entry *entry)
{
    long position;
    size_t bytes;
    int result = 0, error = 0;
    if (entry->fixed_buf == NULL && entry->ptr == NULL) return 0;
    /* Reading an update stream must not insert an output terminator. */
    if (entry->fixed_buf && (fp->_flag & _IORW) && !(fp->_flag & _IOWRT))
        return real_fflush(fp);
    ensure_real_fns();
    if (real_fflush(fp) != 0) return EOF;
    position = ftell(fp);
    if (position < 0) return EOF;
    bytes = (size_t)position;
    if (entry->fixed_buf) {
        size_t copy = bytes > entry->fixed_size ? entry->fixed_size : bytes;
        if (read_prefix(fp, entry->fixed_buf, copy) != 0) { result = EOF; error = errno; }
        ((char *)entry->fixed_buf)[copy < entry->fixed_size ? copy : entry->fixed_size - 1] = 0;
        if (bytes > entry->fixed_size) { result = EOF; error = ENOSPC; }
    } else {
        char *new_buf = (char *)malloc(bytes + 1);
        if (!new_buf) { fp->_flag |= _IOERR; errno = ENOMEM; return EOF; }
        if (read_prefix(fp, new_buf, bytes) != 0) {
            result = EOF; error = errno; free(new_buf);
        } else {
            new_buf[bytes] = 0;
            free(*entry->ptr); *entry->ptr = new_buf; *entry->sizeloc = bytes;
        }
    }
    if (result) { fp->_flag |= _IOERR; errno = error ? error : EIO; }
    return result;
}

static struct memstream_entry *
make_entry(FILE *fp, char **ptr, size_t *sizeloc,
           void *fixed_buf, size_t fixed_size)
{
    struct memstream_entry *entry;

    entry = (struct memstream_entry *)malloc(sizeof(*entry));
    if (entry == NULL)
        return NULL;

    entry->fp         = fp;
    entry->ptr        = ptr;
    entry->sizeloc    = sizeloc;
    entry->fixed_buf  = fixed_buf;
    entry->fixed_size = fixed_size;
    entry->owned_buf  = NULL;

    pthread_mutex_lock(&memstream_list_mutex);
    entry->next    = memstream_list;
    memstream_list = entry;
    pthread_mutex_unlock(&memstream_list_mutex);

    return entry;
}

/* =========================================================================
 * fmemopen
 * ========================================================================= */

FILE *
fmemopen(void *buf, size_t size, const char *mode)
{
    FILE *seed, *fp;
    void *owned = NULL;
    size_t initial = 0;
    int fd, error;
    char native_mode[3];
    struct memstream_entry *entry;
    if (size == 0 || mode == NULL ||
        (mode[0] != 'r' && mode[0] != 'w' && mode[0] != 'a')) {
        errno = EINVAL; return NULL;
    }
    if (!buf) {
        owned = calloc(size, 1);
        if (!owned) return NULL;
        buf = owned;
    }
    ensure_real_fns();
    seed = tmpfile();
    if (!seed) { free(owned); return NULL; }
    if (mode[0] == 'r') initial = size;
    else if (mode[0] == 'a') initial = strnlen((const char *)buf, size);
    else ((char *)buf)[0] = 0;
    if (fwrite(buf, 1, initial, seed) != initial || real_fflush(seed) != 0 ||
        (mode[0] != 'a' && fseek(seed, 0, SEEK_SET) != 0)) {
        error = errno; real_fclose(seed); free(owned); errno = error; return NULL;
    }
    fd = dup(fileno(seed)); error = errno;
    real_fclose(seed);
    if (fd < 0) { free(owned); errno = error; return NULL; }
    native_mode[0] = mode[0];
    native_mode[1] = strchr(mode, '+') ? '+' : '\0'; native_mode[2] = 0;
    fp = fdopen(fd, native_mode);
    if (!fp) { error = errno; close(fd); free(owned); errno = error; return NULL; }
    entry = make_entry(fp, NULL, NULL,
                       mode[0] != 'r' || native_mode[1] ? buf : NULL, size);
    if (!entry) { error = errno; real_fclose(fp); free(owned); errno = error; return NULL; }
    entry->owned_buf = owned;
    return fp;
}

/* =========================================================================
 * open_memstream
 * ========================================================================= */

FILE *
open_memstream(char **ptr, size_t *sizeloc)
{
    FILE *fp;

    if (ptr == NULL || sizeloc == NULL) {
        errno = EINVAL;
        return NULL;
    }

    fp = tmpfile();
    if (fp == NULL)
        return NULL;

    *ptr     = NULL;
    *sizeloc = 0;

    if (make_entry(fp, ptr, sizeloc, NULL, 0) == NULL) {
        ensure_real_fns();
        real_fclose(fp);
        return NULL;
    }

    return fp;
}

/* =========================================================================
 * fclose / fflush interposers
 * ========================================================================= */

int
fclose(FILE *fp)
{
    struct memstream_entry *entry;
    int result = 0, error = 0, closed;
    ensure_real_fns();
    entry = memstream_remove(fp);
    if (entry && memstream_sync(fp, entry) != 0) { result = EOF; error = errno; }
    closed = real_fclose(fp);
    if (entry) { free(entry->owned_buf); free(entry); }
    if (result) { errno = error; return EOF; }
    return closed;
}

int
fflush(FILE *fp)
{
    struct memstream_entry *entry = NULL;

    ensure_real_fns();

    if (fp == NULL) {
        int result = real_fflush(NULL), error = result ? errno : 0;
        pthread_mutex_lock(&memstream_list_mutex);
        for (entry = memstream_list; entry != NULL; entry = entry->next) {
            if (memstream_sync(entry->fp, entry) != 0) { result = EOF; error = errno; }
        }
        pthread_mutex_unlock(&memstream_list_mutex);
        if (result) errno = error;
        return result;
    }
    if (fp != NULL) {
        pthread_mutex_lock(&memstream_list_mutex);
        entry = memstream_find_locked(fp);
        pthread_mutex_unlock(&memstream_list_mutex);

        if (entry != NULL && (entry->fixed_buf != NULL || entry->ptr != NULL))
            return memstream_sync(fp, entry);
    }

    return real_fflush(fp);
}
