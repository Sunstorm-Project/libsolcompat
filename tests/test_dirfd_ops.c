#include <sys/stat.h>
#include <sys/time.h>
#include <fcntl.h>
#include <stdlib.h>
#include <unistd.h>
#include <stdio.h>
#include <dirent.h>
#include <errno.h>
#include <signal.h>
#include <string.h>
#include <sys/wait.h>
#include <poll.h>
#include <pthread.h>
#include "solcompat/at_funcs.h"
#include "solcompat/filesystem.h"

/* Hold openat in a blocking FIFO open while the other thread observes cwd. */
struct reader { int dir, opened; };
static void *wait_fifo(void *arg)
{
    struct reader *r = (struct reader *)arg;
    r->opened = openat(r->dir, "fifo", O_RDONLY);
    return NULL;
}

#define CHECK(x) do { if (!(x)) { fprintf(stderr,"line %d failed: %s (errno %d)\n",__LINE__,#x,errno); ++failures; } } while(0)
int main(void)
{
    char root[] = "/var/tmp/solcompat-dirfd-XXXXXX", fifo[128];
    struct reader reader;
    pthread_t thread;
    struct stat original, observed, st;
    int failures = 0;
    if (!mkdtemp(root) || stat(".", &original)) return 2;
    int dir = open(root, O_RDONLY);
    if (dir < 0) return 2;
    int fd = openat(dir,"target",O_CREAT|O_RDWR,0600);
    if (fd < 0) return 2;
    CHECK(symlinkat("target", dir, "link") == 0);
    struct timespec t[2] = {{1000000000,123456000},{1000000001,123456000}};
    CHECK(utimensat(dir,"link",t,AT_SYMLINK_NOFOLLOW) == -1 && errno == ENOSYS);
    CHECK(fstat(fd,&st) == 0 && st.st_mtime != t[1].tv_sec);
    CHECK(utimensat(dir,"target",t,0) == 0);
    CHECK(fstat(fd,&st) == 0 && st.st_mtim.tv_nsec == 123456000);
    ++t[1].tv_sec;
    int setfd = futimens(fd,t);
    CHECK(setfd == 0 || (setfd == -1 && errno == ENOSYS));
    CHECK(fstat(fd,&st) == 0 && st.st_mtime == t[1].tv_sec - (setfd != 0));
    t[1].tv_nsec = -1;
    CHECK(utimensat(dir,"target",t,0) == -1 && errno == EINVAL);
    CHECK(futimens(-1,NULL) == -1 && errno == EBADF);
    int copy = dup(dir);
    DIR *stream = fdopendir(copy);
    CHECK(stream && dirfd(stream) == copy);
    if (stream) closedir(stream);
    CHECK(fcntl(copy,F_GETFD) < 0 && errno == EBADF);
    if (fcntl(copy,F_GETFD) >= 0) close(copy);
    snprintf(fifo,sizeof fifo,"%s/fifo",root);
    if (mkfifo(fifo,0600)) return 2;
    reader.dir = dir; reader.opened = -1;
    if (pthread_create(&thread,NULL,wait_fifo,&reader)) return 2;
    int writer = -1;
    for (int i = 0; i < 200 && writer < 0; ++i) {
        poll(NULL,0,5);
        CHECK(stat(".", &observed) == 0 && observed.st_ino == original.st_ino && observed.st_dev == original.st_dev);
        writer = open(fifo,O_WRONLY|O_NONBLOCK);
    }
    if (writer < 0) return 2;
    pthread_join(thread,NULL); CHECK(reader.opened >= 0);
    close(writer); close(reader.opened); close(fd);
    unlinkat(dir,"link",0); unlinkat(dir,"target",0); unlink(fifo); close(dir); rmdir(root);
    return !!failures;
}
