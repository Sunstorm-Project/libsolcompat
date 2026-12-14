#ifndef SSTVFS_H
#define SSTVFS_H
#define SSTVFS_ABI 0x53560100
#define SSTVFS_TYPE 0x53560101
#define SSTVFS_FILE 1
#define SSTVFS_DIR 2
#define SSTVFS_LINK 3
#define SSTVFS_OPEN 0x53560200
#define SSTVFS_LARGE 1
#define SSTVFS_DIRECTORY 2
#define SSTVFS_NOFOLLOW 0x20000
#define SSTVFS_WRITE 4
#define SSTVFS_RDWR 8
#define SSTVFS_APPEND 16
#define SSTVFS_NONBLOCK 32
#define SSTVFS_LINKAT 0x53560102
struct sstvfs_pair { const char *from, *to; };
#endif
