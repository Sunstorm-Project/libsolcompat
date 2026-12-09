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
 *   fclose/fflush interposition resolves native libc functions. Callers must
 *   link with -ldl.
 */

#undef _FILE_OFFSET_BITS
#define _FILE_OFFSET_BITS 32
#define _LARGEFILE64_SOURCE 1
#include <stdarg.h>   /* __gnuc_va_list used by Solaris 7 stdio.h prototypes */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <errno.h>
#include <dlfcn.h>
#include <pthread.h>
#include <poll.h>
#include <stdint.h>
#include <limits.h>

/* Solaris FILE error flag, used to report delayed buffer-full errors. */
#include <stdio_impl.h>

/* Solaris 7 libc alone reports success from ftrylockfile without taking
 * a lock. Its funlockfile then aborts. libthread supplies _getfp whenever
 * another thread can be using the stream. */
#pragma weak _getfp

/* Solaris 7 ILP32 FILE stores its descriptor in an unsigned byte. Libc
 * routes its low-level stdio writes through _write, including wide and
 * unlocked output. Keep only capacities in the descriptor table: the
 * raw write path must never dereference a FILE or take a registry lock. */
#include <sys/syscall.h>

static size_t write_capacity[UCHAR_MAX + 1];
static ssize_t (*native_write)(int, const void *, size_t);

static void __attribute__((constructor)) resolve_write(void)
{
    native_write = dlsym(RTLD_NEXT, "_write");
}

static ssize_t forward_write(int fd, const void *buf, size_t size)
{
    if (native_write) return native_write(fd, buf, size);
    /* The runtime linker can perform I/O before library constructors run.
     * Solaris libc's raw _write repeats a kernel ERESTART. */
    ssize_t n;
    do {
        n = syscall(SYS_write, fd, buf, size);
    } while (n < 0 && errno == ERESTART);
    return n;
}

ssize_t _write(int fd, const void *buf, size_t size)
{
    if ((unsigned)fd > UCHAR_MAX || !size) return forward_write(fd, buf, size);
    size_t limit = __atomic_load_n(&write_capacity[fd], __ATOMIC_ACQUIRE);
    if (!limit) return forward_write(fd, buf, size);

    int flags = fcntl(fd, F_GETFL);
    if (flags < 0) return -1;
    off64_t pos;
    if (flags & O_APPEND) {
        struct stat64 st;
        if (fstat64(fd, &st) < 0) return -1;
        pos = st.st_size;
    } else {
        pos = lseek64(fd, 0, SEEK_CUR);
        if (pos < 0) return -1;
    }
    if (pos >= (off64_t)limit) { errno = ENOSPC; return -1; }
    size_t left = limit - (size_t)pos;
    if (size <= left) return forward_write(fd, buf, size);
    ssize_t n = forward_write(fd, buf, left);
    if (n >= 0) errno = ENOSPC;
    return n;
}

/* Native libc stdio entry points, resolved once on demand. */
static int (*real_fileno)(FILE *);
static int (*real_fclose)(FILE *) = NULL;
static int (*real_fflush)(FILE *) = NULL;
static FILE *(*real_freopen)(const char *, const char *, FILE *);
static FILE *(*real_freopen64)(const char *, const char *, FILE *);
static int (*real_fseek)(FILE *, long, int);
static int (*real_fseeko)(FILE *, off_t, int);
static int (*real_fseeko64)(FILE *, off64_t, int);
static int (*real_fsetpos)(FILE *, const fpos_t *);
static int (*real_fsetpos64)(FILE *, const fpos64_t *);

static pthread_mutex_t real_fns_lock = PTHREAD_MUTEX_INITIALIZER;
static void ensure_real_fns(void)
{
    /* Solaris 7 libc's pthread_once stub does not invoke its callback
     * without libpthread. Its mutex stubs are harmless in that single-
     * threaded case; with libpthread this also serializes lazy dlsym. */
    static void *libc;
    pthread_mutex_lock(&real_fns_lock);
    /* RTLD_NEXT skips libc when the application loaded it before libsolcompat. */
    if (libc == NULL)
        libc = dlopen("libc.so.1", RTLD_LAZY | RTLD_LOCAL);
    void *native = libc ? libc : RTLD_NEXT;
    if (real_fclose == NULL)
        real_fclose = (int (*)(FILE *))dlsym(native, "fclose");
    if (real_fflush == NULL)
        real_fflush = (int (*)(FILE *))dlsym(native, "fflush");
    if (real_fseek == NULL) {
        real_freopen = dlsym(native, "freopen");
        real_freopen64 = dlsym(native, "freopen64");
        real_fileno = dlsym(native, "fileno");
        real_fseek = dlsym(native, "fseek");
        real_fseeko = dlsym(native, "fseeko");
        real_fseeko64 = dlsym(native, "fseeko64");
        real_fsetpos = dlsym(native, "fsetpos");
        real_fsetpos64 = dlsym(native, "fsetpos64");
    }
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
struct saved_buffer {
    char *data;
    struct saved_buffer *next;
};

struct memstream_entry {
    FILE                   *fp;
    uint64_t                registration;
    /* open_memstream fields */
    char                  **ptr;
    size_t                 *sizeloc;
    char                   *published;
    size_t                  capacity;
    struct saved_buffer    *saved;
    /* fmemopen-write fields */
    void                   *fixed_buf;
    size_t                  fixed_size;
    int                     backing_fd;
    size_t                  published_size;
    int                     update_mode;
    void                   *owned_buf;
    /* Read-only fmemopen has no copy-back destination. owned_buf, when
     * non-NULL, is released after the underlying native FILE is closed. */
    struct memstream_entry *next;
};

static struct memstream_entry *memstream_list       = NULL;
static pthread_mutex_t         memstream_list_mutex = PTHREAD_MUTEX_INITIALIZER;
static uint64_t                last_registration;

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

int solcompat_fileno(FILE *fp)
{
    pthread_mutex_lock(&memstream_list_mutex);
    int memory_stream = memstream_find_locked(fp) != NULL;
    pthread_mutex_unlock(&memstream_list_mutex);
    if (memory_stream) {
        errno = EBADF;
        return -1;
    }
    ensure_real_fns();
    return real_fileno(fp);
}

/* Read backing data without altering FILE mode, buffering or position.
 * pread also works for a write-only FILE: the tmpfile fd remains O_RDWR. */
static int read_prefix(FILE *fp, void *buf, size_t bytes)
{
    size_t got = 0;
    while (got < bytes) {
        size_t chunk = bytes - got;
        if (chunk > SSIZE_MAX) chunk = SSIZE_MAX;
        ssize_t n = pread64(real_fileno(fp), (char *)buf + got, chunk, (off64_t)got);
        if (n < 0 && errno == EINTR) continue;
        if (n < 0) return EOF;
        if (!n) {
            memset((char *)buf + got, 0, bytes - got);
            break;
        }
        got += (size_t)n;
    }
    return 0;
}

static int publish_dynamic(FILE *fp, struct memstream_entry *entry)
{
    struct stat64 st;
    off64_t position = ftello64(fp);
    if (position < 0 || fstat64(real_fileno(fp), &st) < 0) return EOF;
    off64_t end = position > st.st_size ? position : st.st_size;
    if (end >= SIZE_MAX) { errno = EOVERFLOW; return EOF; }
    size_t bytes = (size_t)end + 1;
    size_t allocation = bytes;
    int extend = position > st.st_size;
    int grow = bytes > entry->capacity;
    struct saved_buffer *saved = NULL;
    if (extend && grow && entry->published) {
        /* Seeking alone does not invalidate a previously published pointer.
         * Grow geometrically when successive seeks require new storage. */
        saved = malloc(sizeof(*saved));
        if (!saved) return EOF;
        if (entry->capacity <= SIZE_MAX / 2 && bytes < 2 * entry->capacity)
            allocation = 2 * entry->capacity;
    }
    char *data = malloc(allocation);
    if (!data && allocation != bytes) {
        allocation = bytes;
        data = malloc(allocation);
    }
    if (!data || read_prefix(fp, data, bytes - 1) < 0 ||
        (extend && ftruncate64(real_fileno(fp), end) < 0)) {
        int error = errno;
        free(saved);
        free(data);
        errno = error;
        return EOF;
    }
    data[end] = 0;
    if (grow) {
        if (saved) {
            saved->data = entry->published;
            saved->next = entry->saved;
            entry->saved = saved;
        } else {
            free(entry->published);
        }
        entry->capacity = allocation;
        entry->published = data;
    } else {
        if (bytes != entry->published_size || memcmp(entry->published, data, bytes) != 0)
            memcpy(entry->published, data, bytes);
        free(data);
    }
    entry->published_size = bytes;
    *entry->ptr = entry->published;
    *entry->sizeloc = (size_t)position;
    return 0;
}

static int
memstream_sync(FILE *fp, struct memstream_entry *entry)
{
    if (!entry->fixed_buf && !entry->ptr) return 0;
    ensure_real_fns();
    int flush_error = real_fflush(fp) != 0;
    if (flush_error && (!entry->fixed_buf || errno != ENOSPC)) return EOF;
    if (entry->ptr) {
        int rc = publish_dynamic(fp, entry);
        if (rc) fp->_flag |= _IOERR;
        return rc;
    }

    struct stat64 st;
    int fd = real_fileno(fp);
    if (fstat64(fd, &st) < 0) goto failed;
    off64_t position = ftello64(fp);
    if (position < 0) goto failed;
    size_t capacity = entry->fixed_size;
    int overflow = st.st_size > (off64_t)capacity;
    size_t length = overflow ? capacity : (size_t)st.st_size;
    if (overflow) {
        /* A native buffered write may have reached the temporary file.
         * Discard the excess before any subsequent seek or read can find
         * it, and reset stdio's cached offset to the accepted position. */
        if (position > (off64_t)capacity) position = capacity;
        if (ftruncate64(fd, capacity) < 0 ||
            real_fseeko64(fp, position, SEEK_SET) < 0) goto failed;
    }
    if (read_prefix(fp, entry->fixed_buf, length) < 0) goto failed;
    if (entry->update_mode) {
        if (length > entry->published_size && length < capacity)
            ((char *)entry->fixed_buf)[length] = 0;
    } else {
        /* A seek alone does not extend the contents. */
        size_t end = position < (off64_t)length ? (size_t)position : length;
        ((char *)entry->fixed_buf)[end < capacity ? end : capacity - 1] = 0;
    }
    entry->published_size = length;
    if (!overflow && !flush_error) return 0;
    errno = ENOSPC;
failed:
    fp->_flag |= _IOERR;
    return EOF;
}

static struct memstream_entry *
register_stream(const struct memstream_entry *details)
{
    struct memstream_entry *entry;

    entry = (struct memstream_entry *)malloc(sizeof(*entry));
    if (entry == NULL)
        return NULL;

    *entry = *details;

    pthread_mutex_lock(&memstream_list_mutex);
    if (entry->fixed_buf)
        __atomic_store_n(&write_capacity[entry->backing_fd], entry->fixed_size,
                         __ATOMIC_RELEASE);
    entry->registration = ++last_registration;
    entry->next    = memstream_list;
    memstream_list = entry;
    pthread_mutex_unlock(&memstream_list_mutex);

    return entry;
}

/* Only fixed memory streams have a caller-supplied upper bound. Forward
 * all other streams to the same libc entry point the caller selected. */
static struct memstream_entry *fixed_stream(FILE *fp)
{
    ensure_real_fns();
    pthread_mutex_lock(&memstream_list_mutex);
    struct memstream_entry *entry = memstream_find_locked(fp);
    if (entry && !entry->fixed_size) entry = NULL;
    pthread_mutex_unlock(&memstream_list_mutex);
    return entry;
}

static int seek_fixed(FILE *fp, struct memstream_entry *entry, off64_t offset, int whence)
{
    off64_t base = 0;
    int result = -1;
    int cancel_state = PTHREAD_CANCEL_ENABLE;
    struct stat64 st;

    pthread_setcancelstate(PTHREAD_CANCEL_DISABLE, &cancel_state);
    flockfile(fp);
    if (memstream_sync(fp, entry) != 0) goto done;
    switch (whence) {
    case SEEK_CUR:
        base = ftello64(fp);
        if (base < 0) goto done;
        break;
    case SEEK_END:
        if (fstat64(real_fileno(fp), &st) < 0) goto done;
        base = st.st_size;
        break;
    case SEEK_SET:
        break;
    default:
        errno = EINVAL;
        goto done;
    }
    if (offset < -base || offset > (off64_t)entry->fixed_size - base) {
        errno = EINVAL;
    } else {
        result = real_fseeko64(fp, base + offset, SEEK_SET);
    }
done:
    funlockfile(fp);
    pthread_setcancelstate(cancel_state, NULL);
    return result;
}

int fseek(FILE *fp, long offset, int whence)
{
    struct memstream_entry *entry = fixed_stream(fp);
    return entry ? seek_fixed(fp, entry, offset, whence) : real_fseek(fp, offset, whence);
}

int fseeko(FILE *fp, off_t offset, int whence)
{
    struct memstream_entry *entry = fixed_stream(fp);
    return entry ? seek_fixed(fp, entry, offset, whence) : real_fseeko(fp, offset, whence);
}

int fseeko64(FILE *fp, off64_t offset, int whence)
{
    struct memstream_entry *entry = fixed_stream(fp);
    return entry ? seek_fixed(fp, entry, offset, whence) : real_fseeko64(fp, offset, whence);
}

int fsetpos(FILE *fp, const fpos_t *pos)
{
    struct memstream_entry *entry = fixed_stream(fp);
    return entry ? seek_fixed(fp, entry, *pos, SEEK_SET) : real_fsetpos(fp, pos);
}

int fsetpos64(FILE *fp, const fpos64_t *pos)
{
    struct memstream_entry *entry = fixed_stream(fp);
    return entry ? seek_fixed(fp, entry, *pos, SEEK_SET) : real_fsetpos64(fp, pos);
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
    fd = dup(real_fileno(seed)); error = errno;
    real_fclose(seed);
    if (fd < 0) { free(owned); errno = error; return NULL; }
    if (fd > UCHAR_MAX) { close(fd); free(owned); errno = EMFILE; return NULL; }
    native_mode[0] = mode[0];
    native_mode[1] = strchr(mode, '+') ? '+' : '\0'; native_mode[2] = 0;
    /* Solaris fdopen("a+") accepts the descriptor without setting
     * O_APPEND. Appends must still write at EOF after a read or seek. */
    if (mode[0] == 'a') {
        int flags = fcntl(fd, F_GETFL);
        if (flags < 0 || fcntl(fd, F_SETFL, flags | O_APPEND) < 0) {
            error = errno; close(fd); free(owned); errno = error; return NULL;
        }
    }
    fp = fdopen(fd, native_mode);
    if (!fp) { error = errno; close(fd); free(owned); errno = error; return NULL; }
    struct memstream_entry entry = {
        .fp = fp, .backing_fd = fd, .owned_buf = owned, .fixed_size = size, .published_size = initial,
        .update_mode = native_mode[1] == '+',
        .fixed_buf = mode[0] != 'r' || native_mode[1] ? buf : NULL
    };
    if (!register_stream(&entry)) { error = errno; real_fclose(fp); free(owned); errno = error; return NULL; }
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

    struct memstream_entry entry = { .fp = fp, .ptr = ptr, .sizeloc = sizeloc };
    if (!register_stream(&entry)) {
        ensure_real_fns();
        real_fclose(fp);
        return NULL;
    }

    return fp;
}

/* =========================================================================
 * fclose / fflush interposers
 * ========================================================================= */

/* Wait for an all-stream flush that acquired this FILE before removal.
 * Publish the final buffer while the native stream still owns its fd. */
static int finish_memory_stream(FILE *fp, struct memstream_entry *entry)
{
    flockfile(fp);
    int rc = memstream_sync(fp, entry);
    int error = errno;
    if (entry->fixed_buf)
        __atomic_store_n(&write_capacity[entry->backing_fd], 0, __ATOMIC_RELEASE);
    funlockfile(fp);
    while (entry->saved) {
        struct saved_buffer *saved = entry->saved;
        entry->saved = saved->next;
        free(saved->data);
        free(saved);
    }
    free(entry->owned_buf);
    free(entry);
    errno = error;
    return rc;
}

int fclose(FILE *fp)
{
    ensure_real_fns();
    struct memstream_entry *entry = memstream_remove(fp);
    if (!entry) return real_fclose(fp);

    int cancel_state = PTHREAD_CANCEL_ENABLE;
    pthread_setcancelstate(PTHREAD_CANCEL_DISABLE, &cancel_state);
    int result = finish_memory_stream(fp, entry);
    int error = errno;
    int closed = real_fclose(fp);
    pthread_setcancelstate(cancel_state, NULL);
    if (result) { errno = error; return EOF; }
    return closed;
}

typedef FILE *(*reopen_fn)(const char *, const char *, FILE *);
static FILE *reopen_stream(reopen_fn reopen, const char *path, const char *mode, FILE *fp)
{
    struct memstream_entry *entry = memstream_remove(fp);
    if (!entry) return reopen(path, mode, fp);

    int cancel_state = PTHREAD_CANCEL_ENABLE;
    pthread_setcancelstate(PTHREAD_CANCEL_DISABLE, &cancel_state);
    /* freopen ignores errors closing the old association and may reuse fp. */
    finish_memory_stream(fp, entry);
    FILE *result = reopen(path, mode, fp);
    pthread_setcancelstate(cancel_state, NULL);
    return result;
}

FILE *freopen(const char *path, const char *mode, FILE *fp)
{
    ensure_real_fns();
    return reopen_stream(real_freopen, path, mode, fp);
}

FILE *freopen64(const char *path, const char *mode, FILE *fp)
{
    ensure_real_fns();
    return reopen_stream(real_freopen64, path, mode, fp);
}

/* Flush registrations present at entry, newest first. A registration
 * number survives closing a stream and recycling its FILE address. Never
 * wait for a FILE lock with the registry locked: its owner may be calling
 * another stdio function that needs the registry. */
static int flush_all_streams(void)
{
    pthread_mutex_lock(&memstream_list_mutex);
    uint64_t cursor = last_registration;
    pthread_mutex_unlock(&memstream_list_mutex);
    int result = real_fflush(NULL), error = result ? errno : 0;

    while (cursor) {
        struct memstream_entry *entry;
        pthread_mutex_lock(&memstream_list_mutex);
        entry = memstream_list;
        while (entry && entry->registration > cursor)
            entry = entry->next;
        if (!entry) {
            pthread_mutex_unlock(&memstream_list_mutex);
            break;
        }
        FILE *fp = entry->fp;
        if (_getfp && ftrylockfile(fp) != 0) {
            pthread_mutex_unlock(&memstream_list_mutex);
            (void)poll(NULL, 0, 1);
            continue;
        }
        cursor = entry->registration - 1;
        pthread_mutex_unlock(&memstream_list_mutex);
        int cancel_state = PTHREAD_CANCEL_ENABLE;
        pthread_setcancelstate(PTHREAD_CANCEL_DISABLE, &cancel_state);
        if (memstream_sync(fp, entry) != 0) { result = EOF; error = errno; }
        if (_getfp) funlockfile(fp);
        pthread_setcancelstate(cancel_state, NULL);
    }
    if (result) errno = error;
    return result;
}

int
fflush(FILE *fp)
{
    ensure_real_fns();
    if (!fp) return flush_all_streams();
    flockfile(fp);
    pthread_mutex_lock(&memstream_list_mutex);
    struct memstream_entry *entry = memstream_find_locked(fp);
    pthread_mutex_unlock(&memstream_list_mutex);
    if (entry && (entry->ptr || entry->fixed_buf)) {
        int cancel_state = PTHREAD_CANCEL_ENABLE;
        pthread_setcancelstate(PTHREAD_CANCEL_DISABLE, &cancel_state);
        int result = memstream_sync(fp, entry);
        funlockfile(fp);
        pthread_setcancelstate(cancel_state, NULL);
        return result;
    }
    funlockfile(fp);
    return real_fflush(fp);
}
