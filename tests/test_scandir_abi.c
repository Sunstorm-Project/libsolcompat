#include <dirent.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <string.h>
#include <stdio.h>
#include <sys/stat.h>

static int only_files(const struct dirent *entry)
{
    return entry->d_name[0] == 'q' && entry->d_name[1] == '-';
}
int main(void)
{
    char dir[] = "/var/tmp/solcompat-scan-XXXXXX";
    char path[128];
    const char *names[] = {"q-b", "q-a"};
    struct dirent **entries = NULL;
    int i, count, failed = 0;
    if (!mkdtemp(dir)) return 1;
    for (i = 0; i < 2; ++i) {
        sprintf(path, "%s/%s", dir, names[i]);
        int fd = open(path, O_CREAT | O_EXCL | O_WRONLY, 0600);
        if (fd < 0 || close(fd)) return 2;
    }
    count = scandir(dir, &entries, only_files, alphasort);
    if (count != 2) failed = 1;
    for (i = 0; i < count; ++i) {
        if (i >= 2 || strcmp(entries[i]->d_name, names[1-i])) failed = 1;
        free(entries[i]);
    }
    free(entries);
    for (i = 0; i < 2; ++i) {
        sprintf(path, "%s/%s", dir, names[i]);
        unlink(path);
    }
    rmdir(dir);
    if (failed) fprintf(stderr, "scandir returned %d matching names\n", count);
    return failed;
}
