/* Built twice so readdir, the callbacks and the returned records all use
 * the caller's native or large-file layout. */
#undef _FILE_OFFSET_BITS
#ifdef SOLCOMPAT_SCANDIR64
#define _FILE_OFFSET_BITS 64

#else
#define _FILE_OFFSET_BITS 32
#endif
#include <dirent.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>
#include <errno.h>

#ifdef SOLCOMPAT_SCANDIR64
int scandir(const char *, struct dirent ***, int (*)(const struct dirent *),
            int (*)(const struct dirent **, const struct dirent **)) __asm__("scandir64");
int alphasort(const struct dirent **, const struct dirent **) __asm__("alphasort64");
#endif

int
scandir(const char *path, struct dirent ***result,
        int (*filter)(const struct dirent *),
        int (*compare)(const struct dirent **, const struct dirent **))
{
    size_t count = 0, capacity = 0;
    struct dirent **list = NULL;
    DIR *dir = opendir(path);
    int error;
    if (!dir) return -1;
    for (;;) {
        struct dirent *entry;
        errno = 0;
        entry = readdir(dir);
        if (!entry) {
            error = errno;
            break;
        }
        if (filter && !filter(entry)) continue;
        if (count == capacity) {
            struct dirent **larger;
            if (capacity > (size_t)-1 / sizeof(*list) / 2) {
                error = EOVERFLOW;
                break;
            }
            capacity = capacity ? capacity * 2 : 32;
            larger = realloc(list, capacity * sizeof(*list));
            if (!larger) { error = ENOMEM; break; }
            list = larger;
        }
        list[count] = malloc(entry->d_reclen);
        if (!list[count]) { error = ENOMEM; break; }
        memcpy(list[count++], entry, entry->d_reclen);
    }
    if (closedir(dir) && !error) error = errno;
    if (error) {
        while (count) free(list[--count]);
        free(list);
        errno = error;
        return -1;
    }
    if (compare && count > 1)
        qsort(list, count, sizeof(*list), (int (*)(const void *, const void *))compare);
    *result = list;
    return (int)count;
}

int
alphasort(const struct dirent **a, const struct dirent **b)
{
    return strcoll((*a)->d_name, (*b)->d_name);
}
