#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>

int main(void)
{
    char *published;
    size_t size;
    FILE *fp = open_memstream(&published, &size);
    if (!fp || fputs("abcdef", fp) < 0 || fflush(fp) || size != 6) return 1;
    uintptr_t saved = (uintptr_t)published;
    if (fflush(NULL)) return 1;
    int moved = (uintptr_t)published != saved;
    if (fseek(fp, 2, SEEK_SET) || fflush(fp)) return 1;
    /* The reported size can shrink on seek. The buffer and its suffix
     * remain valid until a write or close. */
    int lost_suffix = size != 2 || (uintptr_t)published != saved ||
                      memcmp(published, "ab", 2) || published[2] != 'c';
    if (fseek(fp, 10, SEEK_SET) || fflush(fp) || size != 10) return 1;
    if (fseek(fp, 0, SEEK_END)) return 1;
    int lost_end = ftell(fp) != 10;
    if (fclose(fp)) return 1;
    free(published);
    printf("flush moved buffer %d, backward seek lost suffix %d, forward seek lost end %d\n",
           moved, lost_suffix, lost_end);
    return moved || lost_suffix || lost_end;
}
