/* Opt in after including system headers. Never expose a synthetic flag
 * without redirecting both ordinary and large-file open calls. */
#ifndef SST_VFS_API
#define SST_VFS_API 2
#include <fcntl.h>
#include <unistd.h>
#ifdef O_NOFOLLOW
#error "Conflicting no-follow provider"
#endif
#ifdef __cplusplus
extern "C" {
#endif
int sst_vfs_linkat(int, const char *, int, const char *, int);
int sst_vfs_openat(int, const char *, int, ...);
int sst_vfs_openat64(int, const char *, int, ...);
int sst_vfs_ready(void);
int sst_vfs_open(const char *, int, ...);
int sst_vfs_open64(const char *, int, ...);
#ifdef __cplusplus
}
#endif
#define O_NOFOLLOW 0x20000
#undef linkat
#define linkat sst_vfs_linkat
#undef openat
#undef openat64
#define openat64 sst_vfs_openat64
#undef open
#undef open64
#define open64 sst_vfs_open64
#if defined(_FILE_OFFSET_BITS) && _FILE_OFFSET_BITS == 64
#define openat sst_vfs_openat64
#define open sst_vfs_open64
#else
#define openat sst_vfs_openat
#define open sst_vfs_open
#endif
#endif
