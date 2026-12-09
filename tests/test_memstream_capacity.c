#include <stdio.h>
#include <errno.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/wait.h>
#include <string.h>

/* A buffered write can report a short write at flush time. The discarded
 * bytes must stay outside the logical file after clearing the error. */
static int recovery(int seek, int all)
{
    char storage[6] = "!....?";
    char got[8] = "";
    FILE *fp = fmemopen(storage + 1, 4, "w+");
    if (!fp || fwrite("1234567", 1, 7, fp) != 7) return 1;
    errno = 0;
    int rc = seek ? fseek(fp, 0, SEEK_SET) : fflush(all ? NULL : fp);
    if (rc == 0 || errno != ENOSPC || !ferror(fp) || ftell(fp) != 4 ||
        memcmp(storage, "!1234?", 6)) return 1;
    clearerr(fp);
    if (fseek(fp, 0, SEEK_END) || ftell(fp) != 4 ||
        fseek(fp, 0, SEEK_SET) || fread(got, 1, sizeof(got), fp) != 4 ||
        !feof(fp) || memcmp(got, "1234", 4)) return 1;
    if (fseek(fp, 2, SEEK_SET) || fputc('X', fp) == EOF || fclose(fp)) return 1;
    return memcmp(storage, "!12X4?", 6) != 0;
}

static int write_only(void)
{
    char storage[9] = "!......?";
    FILE *fp = fmemopen(storage + 1, 6, "w");
    if (!fp || fputs("abcde", fp) < 0 || fseek(fp, 1, SEEK_SET)) return 1;
    if (memcmp(storage, "!abcde\0?", 8)) return 1;
    if (fputc('Z', fp) == EOF || fclose(fp)) return 1;
    return memcmp(storage, "!aZ\0de\0?", 8) != 0;
}

static int reopened(int large)
{
    char path[] = "/tmp/solcompat-reopen-XXXXXX", memory[4] = "";
    int fd = mkstemp(path);
    if (fd < 0) return 1;
    close(fd);
    FILE *fp = fmemopen(memory, sizeof(memory), "w+");
    if (!fp || fputs("old", fp) < 0) return 1;
    fp = large ? freopen64(path, "w+", fp) : freopen(path, "w+", fp);
    if (!fp) { unlink(path); return 1; }
    int bad = fileno(fp) < 0 || strcmp(memory, "old") ||
        fputs("ordinary", fp) < 0 || fflush(fp) || ftell(fp) != 8;
    if (fclose(fp)) bad = 1;
    fp = fopen(path, "r");
    unlink(path);
    char text[9] = "";
    if (!fp || fread(text, 1, 8, fp) != 8 || strcmp(text, "ordinary")) bad = 1;
    if (fp) fclose(fp);
    return bad || strcmp(memory, "old");
}

static int failed_reopen(void)
{
    char *text = NULL;
    size_t size = 0;
    FILE *fp = open_memstream(&text, &size);
    if (!fp || fputs("published", fp) < 0) return 1;
    if (freopen("/dev/null/missing", "r", fp)) return 1;
    int bad = size != 9 || !text || strcmp(text, "published");
    free(text);
    return bad;
}

/* A failed reopen consumes its FILE even when the old implementation
 * leaves it registered. Isolate cases so a failed case cannot corrupt
 * the stream state used by any later case or by process-exit flushing. */
static int run_case(int which)
{
    switch (which) {
    case 0: return recovery(0, 0);
    case 1: return recovery(0, 1);
    case 2: return recovery(1, 0);
    case 3: return write_only();
    case 4: return reopened(0);
    case 5: return reopened(1);
    default: return failed_reopen();
    }
}

int main(void)
{
    const char *names[] = {"flush", "flush all", "seek", "write-only seek",
        "freopen", "freopen64", "failed reopen"};
    int failures = 0;
    for (int i = 0; i < 7; ++i) {
        pid_t pid = fork();
        if (pid < 0) return 2;
        if (!pid) _exit(run_case(i) != 0);
        int status;
        if (waitpid(pid, &status, 0) != pid) return 2;
        if (!WIFEXITED(status) || WEXITSTATUS(status)) {
            printf("Failed memory stream %s\n", names[i]);
            ++failures;
        }
    }
    printf("Memory stream capacity and reopening: %d failures\n", failures);
    return failures != 0;
}
