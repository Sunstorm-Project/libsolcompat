/*
 * solcompat/stdio_ext.h — Missing stdio functions
 *
 * vasprintf, asprintf, dprintf, getline, getdelim, fmemopen, open_memstream
 */
#ifndef SOLCOMPAT_STDIO_EXT_H
#define SOLCOMPAT_STDIO_EXT_H

#include <stdio.h>
#include <stdarg.h>

#ifdef __cplusplus
extern "C" {
#endif

int vasprintf(char **strp, const char *fmt, va_list ap);

int asprintf(char **strp, const char *fmt, ...);

int dprintf(int fd, const char *fmt, ...);
int vdprintf(int fd, const char *fmt, va_list ap);

ssize_t getline(char **lineptr, size_t *n, FILE *stream);

ssize_t getdelim(char **lineptr, size_t *n, int delim, FILE *stream);

/* Native fwrite calls libc fileno to get its backing descriptor. Direct
 * application calls and function pointers use the memory-stream check. */
#ifdef fileno
#undef fileno
#endif
int solcompat_fileno(FILE *stream);
#if defined(__GNUC__)
extern int fileno(FILE *stream) __asm__("solcompat_fileno");
#else
#define fileno solcompat_fileno
#endif

FILE *fmemopen(void *buf, size_t size, const char *mode);

FILE *open_memstream(char **ptr, size_t *sizeloc);

/*
 * fclose and fflush are interposed by memstream.c to support open_memstream.
 * The standard declarations from <stdio.h> already cover them; no extra
 * declarations are needed here.
 */

/* --- preadv / pwritev (scatter/gather I/O at offset) --- */
#include <sys/uio.h>
#if defined(_FILE_OFFSET_BITS) && _FILE_OFFSET_BITS == 64
#define preadv preadv64
#define pwritev pwritev64
#endif
ssize_t preadv(int fd, const struct iovec *iov, int iovcnt, off_t offset);
ssize_t pwritev(int fd, const struct iovec *iov, int iovcnt, off_t offset);
#if defined(_LARGEFILE64_SOURCE)
ssize_t preadv64(int fd, const struct iovec *iov, int iovcnt, off64_t offset);
ssize_t pwritev64(int fd, const struct iovec *iov, int iovcnt, off64_t offset);
#endif

#ifdef __cplusplus
}
#endif

#endif /* SOLCOMPAT_STDIO_EXT_H */
