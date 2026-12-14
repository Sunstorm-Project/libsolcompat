/* Verify registration, persistent node permissions and the live protocol. */
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/ioctl.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdio.h>
#include <grp.h>
#include "sstvfs.h"

int main(void)
{
    struct stat st;
    struct group *sys = getgrnam("sys");
    int fd = open("/devices/pseudo/sstvfs@0:ctl", O_RDONLY);
    if (fd < 0) { perror("sstvfs ctl"); return 1; }
    if (!sys || fstat(fd, &st) || !S_ISCHR(st.st_mode) ||
        (st.st_mode & 07777) != 0444 || st.st_uid || st.st_gid != sys->gr_gid) {
        fputs("Expected sstvfs ctl character device 0444 root sys\n", stderr);
        return 1;
    }
    if (ioctl(fd, SSTVFS_ABI, 0) != 3) {
        fputs("Expected SSTvfs ABI 3\n", stderr);
        return 1;
    }
    if (close(fd)) { perror("sstvfs close"); return 1; }
    puts("PASS: SSTvfs ABI 3, ctl 0444 root sys");
    return 0;
}
