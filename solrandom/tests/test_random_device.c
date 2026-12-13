/* Installed-device functional checks. No output or seed material is logged. */
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#define NODE "/devices/pseudo/solrandom@0:urandom"
#define SEED_NODE "/devices/pseudo/solrandom@0:seed"

static int probe(int fd)
{
    unsigned char a[4097], b[4097];
    int i;
    static const int sizes[] = {1, 31, 32, 33, 255, 256, 257, 513, 4097};
    for (i = 0; i < 9; i++) {
        int n = sizes[i];
        if (read(fd, a, n) != n || read(fd, b, n) != n)
            return 1;
        if (n >= 32 && memcmp(a, b, n) == 0)
            return 1;
    }
    return 0;
}

int main(void)
{
    struct stat st, node;
    int fd, i, status;
    if (stat(NODE, &node) || stat("/dev/urandom", &st) ||
        !S_ISCHR(st.st_mode) || node.st_rdev != st.st_rdev)
        return 1;
    if (open(NODE, O_WRONLY) >= 0 || open(SEED_NODE, O_RDONLY) >= 0)
        return 2;
    if (geteuid() && open(SEED_NODE, O_WRONLY) >= 0)
        return 3;
    fd = open(NODE, O_RDONLY);
    if (fd < 0)
        return 4;
    for (i = 0; i < 4; i++) {
        pid_t child = fork();
        if (!child)
            _exit(probe(fd));
        if (child < 0)
            return 5;
    }
    for (i = 0; i < 4; i++)
        if (wait(&status) < 0 || !WIFEXITED(status) || WEXITSTATUS(status))
            return 6;
    close(fd);
    puts("PASS: device identity, access modes, four readers and short/large reads");
    return 0;
}
