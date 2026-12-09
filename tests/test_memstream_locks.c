#define _REENTRANT 1
#define _FILE_OFFSET_BITS 32
#define _LARGEFILE64_SOURCE 1
#include <stdio.h>
#include <pthread.h>
#include <poll.h>
#include <unistd.h>
#include <errno.h>
#include <stdlib.h>

/* Stop one flush during buffer publication, after libc has flushed the
 * backing file. Observe its stream lock and open another memory stream. */
static int entered[2], resume[2], opened[2];
static pthread_t flusher;
static int observing;
static FILE *stream;
static ssize_t observed_pread64(int fd, void *ptr, size_t len, off64_t offset)
{
    if (observing && pthread_equal(pthread_self(), flusher)) {
        char c;
        if (write(entered[1], "r", 1) != 1 || read(resume[0], &c, 1) != 1) abort();
    }
    return pread64(fd, ptr, len, offset);
}
#define pread64 observed_pread64
#include "../src/memstream.c"
#undef pread64

static void *flush_stream(void *all)
{
    flusher = pthread_self();
    return fflush(all ? NULL : stream) ? (void *)1 : NULL;
}

static void *open_stream(void *unused)
{
    char *data;
    size_t size;
    FILE *other = open_memstream(&data, &size);
    if (!other || write(opened[1], "r", 1) != 1 || fclose(other)) return (void *)1;
    free(data);
    return NULL;
}

static int exercise(int all)
{
    char *data, c;
    size_t size;
    pthread_t first, second;
    void *result;
    struct pollfd event = { opened[0], POLLIN, 0 };
    int bad = 0;
    stream = open_memstream(&data, &size);
    if (!stream || fputs("hello", stream) < 0) return 1;
    observing = 1;
    if (pthread_create(&first, NULL, flush_stream, all ? &all : NULL) ||
        read(entered[0], &c, 1) != 1) abort();
    if (ftrylockfile(stream) == 0) {
        bad = 1;
        funlockfile(stream);
    }
    if (pthread_create(&second, NULL, open_stream, NULL)) abort();
    if (poll(&event, 1, 2000) != 1) bad = 1;
    if (write(resume[1], "r", 1) != 1 || pthread_join(first, &result) || result ||
        pthread_join(second, &result) || result || read(opened[0], &c, 1) != 1) abort();
    observing = 0;
    if (size != 5 || strcmp(data, "hello") || fclose(stream)) return 1;
    free(data);
    printf("flush %s stream lock and independent open: %s\n",
           all ? "all" : "one", bad ? "failed" : "passed");
    return bad;
}

int main(void)
{
    alarm(20);
    if (pipe(entered) || pipe(resume) || pipe(opened)) return 1;
    int one = exercise(0);
    return exercise(1) || one;
}
