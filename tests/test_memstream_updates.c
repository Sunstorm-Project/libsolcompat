#include <stdio.h>
#include <errno.h>
#include <stdlib.h>
#include <unistd.h>
#include <string.h>

/* The buffer size of r+ includes all the initial bytes, including zeros.
 * Flushing an overwrite in the middle must preserve the suffix. */
static int update(int all, int read_after)
{
    char buffer[] = "abc\0efgh";
    FILE *stream = fmemopen(buffer, sizeof(buffer), "r+");
    if (!stream || fseek(stream, 1, SEEK_SET) || fputc('X', stream) == EOF)
        return 1;
    if (read_after && (fseek(stream, 0, SEEK_SET) || fgetc(stream) != 'a'))
        return 1;
    if (fflush(all ? NULL : stream) || memcmp(buffer, "aXc\0efgh", sizeof(buffer)))
        return 1;
    return fclose(stream) || memcmp(buffer, "aXc\0efgh", sizeof(buffer));
}

static int growing(void)
{
    char buffer[8];
    memset(buffer, '!', sizeof(buffer));
    FILE *stream = fmemopen(buffer, sizeof(buffer), "w+");
    if (!stream || fputs("abc", stream) < 0 || fseek(stream, 1, SEEK_SET) ||
        fputc('X', stream) == EOF || fflush(stream) ||
        memcmp(buffer, "aXc\0!!!!", sizeof(buffer))) return 1;
    if (fseek(stream, 0, SEEK_END) || ftell(stream) != 3 ||
        fwrite("defgh", 1, 5, stream) != 5 || fclose(stream)) return 1;
    return memcmp(buffer, "aXcdefgh", sizeof(buffer)) != 0;
}

static int descriptors(void)
{
    char buffer[8] = "abc";
    const char *modes[] = {"r", "r+", "w", "a+"};
    char *data = NULL;
    size_t size = 0;
    int (*get_descriptor)(FILE *) = fileno;
    if (fileno(stdout) != STDOUT_FILENO || get_descriptor(stderr) != STDERR_FILENO)
        return 1;
    for (size_t i = 0; i < sizeof(modes) / sizeof(modes[0]); ++i) {
        FILE *stream = fmemopen(buffer, sizeof(buffer), modes[i]);
        if (!stream) return 1;
        errno = 0;
        if (fileno(stream) != -1 || errno != EBADF || fclose(stream)) return 1;
    }
    FILE *stream = open_memstream(&data, &size);
    if (!stream) return 1;
    errno = 0;
    if (get_descriptor(stream) != -1 || errno != EBADF || fclose(stream)) return 1;
    free(data);
    return 0;
}

int main(void)
{
    if (descriptors()) return 2;
    int overwrite = update(0, 0);
    int all = update(1, 0);
    int transition = update(0, 1);
    int growth = growing();
    printf("overwrite %d, flush all %d, write then read %d, growth %d\n",
           overwrite, all, transition, growth);
    return overwrite || all || transition || growth;
}
