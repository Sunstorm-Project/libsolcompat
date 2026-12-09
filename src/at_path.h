#ifndef SOLCOMPAT_AT_PATH_H
#define SOLCOMPAT_AT_PATH_H
#include <fcntl.h>
#include <errno.h>
#include <limits.h>
#include <string.h>
extern int solcompat_snprintf(char *, size_t, const char *, ...);

/* Solaris 7 procfs traverses the referenced directory even after a rename.
 * The dot component enters the real vnode before a create or removal. */
static const char *
at_path(int dirfd, const char *path, char buffer[PATH_MAX])
{
    int length;
    if (!path) { errno = EFAULT; return NULL; }
    if (!*path) { errno = ENOENT; return NULL; }
    if (*path == '/' || dirfd == -3041965 || dirfd == -100) {
        if (strlen(path) >= PATH_MAX) { errno = ENAMETOOLONG; return NULL; }
        return path;
    }
    if (fcntl(dirfd, F_GETFD) < 0) return NULL;
    length = solcompat_snprintf(buffer, PATH_MAX, "/proc/self/fd/%d/./%s", dirfd, path);
    if (length < 0 || length >= PATH_MAX) { errno = ENAMETOOLONG; return NULL; }
    return buffer;
}
#endif
