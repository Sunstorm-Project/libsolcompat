#include <sys/types.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <stdio.h>
#include <unistd.h>
#include <errno.h>
#include <sst_vfs.h>
#define CHECK(x) do { if (!(x)) { perror(#x); return 1; } } while (0)
int main(void) {
    int dir, fd, i;
    struct stat a,b;
    char c;
    CHECK(mkdir("parent",0700)==0);
    dir=openat(AT_FDCWD,"parent",O_RDONLY|O_DIRECTORY|O_NOFOLLOW);
    CHECK(dir>=0);
    CHECK(rename("parent","held")==0);
    fd=open("held/file",O_WRONLY|O_CREAT|O_EXCL,0600);
    CHECK(fd>=0 && write(fd,"x",1)==1 && fstat(fd,&a)==0 && close(fd)==0);
    CHECK(symlink("file","held/link")==0);
    CHECK(symlink("missing","held/dangling")==0);
    for (i=0;i<64;i++) {
        fd=openat(dir,"file",O_RDONLY|O_NOFOLLOW|O_CLOEXEC);
        CHECK(fd>=0 && fstat(fd,&b)==0 && a.st_ino==b.st_ino && a.st_dev==b.st_dev);
        CHECK(fcntl(fd,F_GETFD)==FD_CLOEXEC && read(fd,&c,1)==1 && c=='x' && close(fd)==0);
        CHECK(openat(dir,"link",O_RDONLY|O_NOFOLLOW)==-1 && errno==ELOOP);
        CHECK(openat(dir,"dangling",O_RDONLY|O_NOFOLLOW)==-1 && errno==ELOOP);
        CHECK(openat(dir,"file",O_RDONLY|O_DIRECTORY|O_NOFOLLOW)==-1 && errno==ENOTDIR);
    }
    CHECK(getuid()!=0);
    CHECK(openat(dir,"link",O_WRONLY|O_TRUNC|O_NOFOLLOW)==-1 && errno==ELOOP);
    CHECK(openat(dir,"dangling",O_WRONLY|O_CREAT|O_NOFOLLOW,0600)==-1 && errno==ELOOP);
    CHECK(lstat("held/missing",&b)==-1 && errno==ENOENT);
    CHECK(stat("held/file",&b)==0 && b.st_size==1);
    fd=openat(dir,"file",O_RDWR|O_TRUNC|O_NOFOLLOW);
    CHECK(fd>=0 && fstat(fd,&b)==0 && b.st_size==0 && write(fd,"ok",2)==2 && close(fd)==0);
    fd=openat(dir,"new",O_RDWR|O_CREAT|O_EXCL|O_NOFOLLOW,0600);
    CHECK(fd>=0 && close(fd)==0);
    CHECK(linkat(dir,"link",dir,"second",0)==0);
    CHECK(lstat("held/link",&a)==0 && lstat("held/second",&b)==0 &&
          S_ISLNK(b.st_mode) && a.st_ino==b.st_ino && a.st_dev==b.st_dev);
    CHECK(linkat(dir,"file",dir,"second",0)==-1 && errno==EEXIST);
    CHECK(linkat(dir,"file",dir,"hard",0)==0);
    CHECK(stat("held/hard",&a)==0 && stat("held/file",&b)==0 && a.st_ino==b.st_ino);
    CHECK(openat(AT_FDCWD,"../private",O_RDONLY|O_NOFOLLOW)==-1 && errno==EACCES);
    CHECK(openat(AT_FDCWD,"../private",O_WRONLY|O_TRUNC|O_NOFOLLOW)==-1 && errno==EACCES);
    CHECK(linkat(dir,"file",AT_FDCWD,"../forbidden",0)==-1 && errno==EACCES);
    CHECK(linkat(dir,"link",dir,"followed",AT_SYMLINK_FOLLOW)==0);
    CHECK(lstat("held/followed",&b)==0 && S_ISREG(b.st_mode) && a.st_ino==b.st_ino);
    CHECK(linkat(dir,"dangling",dir,"invalid",AT_SYMLINK_FOLLOW)==-1 && errno==ENOENT);
    CHECK(close(dir)==0);
    puts("PASS: unprivileged reads, writes, hard links, symlink identity and access denial");
    printf("PASS: %d-bit off_t, 64 UFS reads, file identity, rename, CLOEXEC, symlink rejection\n", (int)sizeof(off_t)*8);
    return 0;
}
