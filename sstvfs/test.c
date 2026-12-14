#include <sys/types.h>
#include <sys/stat.h>
#include <sys/ioctl.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <stdio.h>
#include "../src/at_path.h"
#include "sstvfs.h"
#define CHECK(x) do { if (!(x)) { perror(#x); return 1; } } while (0)
int main(void) {
    int ctl, dir, file;
    char b[PATH_MAX];
    ctl=open("/devices/pseudo/sstvfs@0:ctl",O_RDONLY);
    CHECK(ctl>=0);
    CHECK(ioctl(ctl,SSTVFS_ABI,0)==2);
    CHECK(mkdir("parent",0700)==0);
    dir=open("parent",O_RDONLY);
    CHECK(dir>=0);
    CHECK(rename("parent","held")==0);
    file=open("held/file",O_WRONLY|O_CREAT|O_EXCL,0600);
    CHECK(file>=0 && close(file)==0);
    CHECK(symlink("file","held/link")==0);
    CHECK(symlink("missing","held/dangling")==0);
    CHECK(ioctl(ctl,SSTVFS_TYPE,"held")==SSTVFS_DIR);
    CHECK(ioctl(ctl,SSTVFS_TYPE,at_path(dir,"file",b))==SSTVFS_FILE);
    CHECK(ioctl(ctl,SSTVFS_TYPE,at_path(dir,"link",b))==SSTVFS_LINK);
    CHECK(ioctl(ctl,SSTVFS_TYPE,at_path(dir,"dangling",b))==SSTVFS_LINK);
    CHECK(ioctl(ctl,SSTVFS_TYPE,at_path(dir,"missing",b))==-1 && errno==ENOENT);
    CHECK(close(dir)==0 && close(ctl)==0);
    puts("PASS: SSTvfs ABI, renamed parent, file, directory, links and missing entry");
    return 0;
}
