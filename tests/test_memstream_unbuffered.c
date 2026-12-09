#include <stdio.h>
#include <wchar.h>
#include <errno.h>
#include <unistd.h>
#include <string.h>
#include <signal.h>

static int immediate(int api)
{
    char buf[6] = "!ab\0.?";
    FILE *fp = fmemopen(buf + 1, 4, api == 7 ? "a+" : "w+");
    if (!fp || setvbuf(fp, NULL, _IONBF, 0)) return 1;
    int bad = 0;
    if (api == 7) {
        if (fputs("cd", fp) < 0 || fseek(fp, 0, SEEK_SET)) bad = 1;
    } else if (api == 5) {
        for (int i = 0; i < 4; ++i) if (fputwc(L'x', fp) == WEOF) bad = 1;
    } else if (api == 0) {
        if (fwrite("xxx", 1, 3, fp) != 3) bad = 1;
    } else if (fwrite("xxxx", 1, 4, fp) != 4) bad = 1;

    errno = 0;
    switch (api) {
    case 0: bad |= fwrite("xy", 1, 2, fp) != 1; break;
    case 1: bad |= fputc('!', fp) != EOF; break;
    case 2: bad |= putc('!', fp) != EOF; break;
    case 3: bad |= fputs("extra", fp) >= 0; break;
    case 4: bad |= fprintf(fp, "%d", 42) >= 0; break;
    case 5: bad |= fputwc(L'!', fp) != WEOF; break;
    case 6: bad |= putc_unlocked('!', fp) != EOF; break;
    case 7: bad |= fputc('!', fp) != EOF; break;
    }
    bad |= !ferror(fp) || errno != ENOSPC;
    clearerr(fp);
    if (fflush(fp) || fseek(fp, 0, SEEK_END) || ftell(fp) != 4) bad = 1;
    if (fclose(fp)) bad = 1;
    return bad || memcmp(buf, api == 7 ? "!abcd?" : "!xxxx?", 6);
}

static int signal_fd;
static void write_signal(int sig)
{
    (void)sig;
    if (write(signal_fd, "s", 1) != 1) _exit(2);
}

static int ordinary(void)
{
    char buf[2] = "", c;
    FILE *fp = fmemopen(buf, sizeof(buf), "w+");
    int p[2];
    if (!fp || pipe(p)) return 1;
    signal_fd = p[1];
    if (signal(SIGUSR1, write_signal) == SIG_ERR || raise(SIGUSR1) ||
        read(p[0], &c, 1) != 1 || c != 's') return 1;
    close(p[0]); close(p[1]);
    if (fclose(fp)) return 1;
    fp = tmpfile();
    if (!fp || setvbuf(fp, NULL, _IONBF, 0) || fwrite("normal", 1, 6, fp) != 6 ||
        ftell(fp) != 6 || fclose(fp)) return 1;
    return 0;
}

int main(void)
{
    const char *names[] = {"fwrite", "fputc", "putc", "fputs", "fprintf",
        "fputwc", "putc_unlocked", "append after seek"};
    int failures = ordinary();
    for (int i = 0; i < 8; ++i) {
        if (immediate(i)) { ++failures; printf("Failed %s\n", names[i]); }
    }
    printf("Unbuffered output: %d failures\n", failures);
    return failures != 0;
}
