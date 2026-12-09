/* Installed-header consumers must agree with both native and large-file ABIs. */
#define _LARGEFILE64_SOURCE 1
#include <sys/types.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <limits.h>
#include <solcompat/at_funcs.h>

static char fixture[4096];
static int guarded_stat(int dir) {
    struct { struct stat value; unsigned char guard[256]; } box;
    struct stat expected; size_t i;
    memset(&box, 0xa5, sizeof box);
    if (stat("target", &expected) || fstatat(dir, "target", &box.value, 0)) return 1;
    for (i = 0; i < sizeof box.guard; ++i) if (box.guard[i] != 0xa5) return 1;
    return box.value.st_size != expected.st_size || box.value.st_mode != expected.st_mode;
}
static int large_stat(int dir) {
    int fd = open64("large", O_CREAT|O_RDWR, 0600), rc;
    if (fd < 0) { perror("open64 sparse fixture"); return 1; }
    if (ftruncate64(fd, ((off64_t)1 << 32) + 23) < 0) { perror("ftruncate64 sparse fixture"); close(fd); return 1; }
    close(fd); errno = 0;
    /* Leave enough storage around the native stat for a buggy implementation. */
    {
        struct { struct stat st; unsigned char extra[256]; } storage;
        memset(&storage, 0, sizeof storage);
        rc = fstatat(dir, "large", &storage.st, 0);
#if _FILE_OFFSET_BITS == 64
        rc = rc || storage.st.st_size != ((off64_t)1 << 32) + 23;
#else
        rc = rc != -1 || errno != EOVERFLOW;
#endif
    }
    unlink("large"); return rc;
}
static int open_flags(int dir) {
    int fd = openat(dir, "target", O_RDONLY|O_CLOEXEC), rc;
    if (fd < 0) return 1; rc = !(fcntl(fd, F_GETFD) & FD_CLOEXEC); close(fd);
    if (rc) return 1;
    fd = openat(dir, "target", O_RDONLY|O_DIRECTORY);
    if (fd >= 0) { close(fd); return 1; }
    if (errno != ENOTDIR) return 1;
    if (mkfifo("pipe", 0600)) return 1;
    fd = openat(dir, "pipe", O_RDONLY|O_DIRECTORY);
    if (fd >= 0) { close(fd); unlink("pipe"); return 1; }
    rc = errno != ENOTDIR; unlink("pipe"); if (rc) return 1;
    fd = openat(dir, ".", O_RDONLY|O_DIRECTORY);
    if (fd < 0) return 1;
    rc = !!(fcntl(fd, F_GETFL) & O_NONBLOCK); close(fd); if (rc) return 1;
    fd = openat(dir, "target", O_WRONLY|O_TRUNC|O_DIRECTORY);
    if (fd >= 0) { close(fd); return 1; }
    if (errno != ENOTSUP) return 1;
    fd = open("target", O_RDONLY);
    if (fd < 0) return 1;
    { char b[4] = {0}; int count = read(fd, b, 4); close(fd); if (count != 3 || memcmp(b, "abc", 3)) return 1; }
#ifdef O_NOFOLLOW
    fd = openat(dir, "target", O_RDONLY|O_NOFOLLOW);
    if (fd < 0) return 1;
    close(fd);
    fd = openat(dir, "link", O_RDONLY|O_NOFOLLOW);
    if (fd >= 0) { close(fd); return 1; }
    return errno != ELOOP;
#else
    fd = openat(dir, "link", O_RDONLY|0x20000);
    if (fd >= 0) { close(fd); return 1; }
    return errno != ENOTSUP;
#endif
}
static int safe_flags(int dir) {
    struct stat st;
    if (fchmodat(dir, "link", 0644, AT_SYMLINK_NOFOLLOW) != -1 || errno != ENOTSUP) return 1;
    if (stat("target", &st) || (st.st_mode & 0777) != 0600) return 1;
    /* When both credential sets match, native access checks the requested IDs. */
    if (getuid() == geteuid() && getgid() == getegid() &&
        faccessat(dir, "target", R_OK, AT_EACCESS) != 0) return 1;
    if (fstatat(dir, "target", &st, 0x8000) != -1 || errno != EINVAL) return 1;
    return 0;
}
static int long_rename(void) {
    char component[241], subdir[241], current[4096], full[1100], invalid[1102], destination[4096];
    size_t len; int fd, rc, i, levels = 0;
    memset(component, 'd', 240); component[240] = 0; strcpy(subdir, component);
    for (i = 0; i < 3; ++i) { if (mkdir(component, 0700) || chdir(component)) return 1; ++levels; }
    if (!getcwd(current, sizeof current)) return 1;
    /* Build an existing path of exactly 1023 bytes, then append one byte.
     * A truncating renameat will operate on the existing file instead. */
    len = strlen(current);
    while (len + 256 < 1023) {
        if (mkdir(component, 0700) || chdir(component) || !getcwd(current, sizeof current)) return 1;
        ++levels; len = strlen(current);
    }
    if (len + 1 >= 1023 || 1023 - len - 1 > 255) return 1;
    memset(component, 'f', 1023 - len - 1); component[1023 - len - 1] = 0;
    fd = open(component, O_CREAT|O_WRONLY, 0600); if (fd < 0) return 1; close(fd);
    snprintf(full, sizeof full, "%s/%s", current, component);
    snprintf(invalid, sizeof invalid, "%sX", full);
    snprintf(destination, sizeof destination, "%s/renamed-unexpected", fixture);
    errno = 0; rc = renameat(AT_FDCWD, invalid, 0, destination);
    rc = rc != -1 || errno != ENAMETOOLONG || access(component, F_OK) != 0;
    /* Remove fixture directories from the deepest level without a shell. */
    unlink(component); unlink(destination);
    for (i = 0; i < levels; ++i) { if (chdir("..") || rmdir(subdir)) return 1; }
    return rc;
}
int main(void) {
    char template[] = "/var/tmp/solcompat-fs-XXXXXX", saved[4096]; int fd, dir, failures = 0, rc;
    alarm(15);
    if (!getcwd(saved, sizeof saved) || !mkdtemp(template) || chdir(template)) return 2;
    if (!getcwd(fixture, sizeof fixture)) return 2;
    fd = open("target", O_CREAT|O_WRONLY, 0600); if (fd < 0) return 2;
    if (write(fd, "abc", 3) != 3) return 2; close(fd);
    if (symlink("target", "link")) return 2;
    dir = open(".", O_RDONLY); if (dir < 0) return 2;
#define CHECK(name, expr) do { rc = (expr); printf("%s %s\n", rc ? "FAIL" : "PASS", name); failures += rc != 0; } while (0)
    CHECK("fstatat buffer ABI", guarded_stat(dir));
    CHECK("fstatat sparse large-file ABI", large_stat(dir));
    CHECK("openat flags", open_flags(dir));
    CHECK("unsupported/invalid flags preserve target", safe_flags(dir));
    chmod("target", 0600);
    CHECK("overlong rename leaves existing file", long_rename());
    fchdir(dir); close(dir); unlink("link"); unlink("target");
    chdir(saved); rmdir(template);
    alarm(0); return failures != 0;
}
