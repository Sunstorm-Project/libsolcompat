/* Ordinary installed headers alone select the matching ABI in C and C++. */
#include <sys/types.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include <string.h>
int main(void) {
    struct { struct stat st; unsigned char guard[128]; } out;
    unsigned i; int fd;
    memset(&out, 0xa5, sizeof out);
    fd = openat(AT_FDCWD, "/dev/null", O_RDONLY);
    if (fd < 0) return 1;
    close(fd);
    if (fstatat(AT_FDCWD, "/dev/null", &out.st, 0) || !S_ISCHR(out.st.st_mode)) return 1;
    for (i = 0; i < sizeof out.guard; ++i) if (out.guard[i] != 0xa5) return 1;
    return 0;
}
