/* Solaris 7 processor capabilities and ELF startup information. */
#include "../sysroot-overlay/usr/include/sys/auxv.h"
#include <sys/syscall.h>
#include <unistd.h>
#include <errno.h>
#include <fcntl.h>
#include <string.h>

int
getisax(uint32_t *array, int n)
{
    if (array && n > 0) {
        memset(array, 0, (size_t)n * sizeof(uint32_t));
    }
    return 0;
}

/* Solaris procfs supplies the original exec vector, including zero-valued
 * entries. Record it once so credential checks also work after chroot,
 * descriptor exhaustion, and fork. On failure keep environment access off. */
static auxv_t startup[64];
static size_t entries;
static int secure_start = 1;
static uid_t startup_uid;
static gid_t startup_gid;

static const auxv_t *entry(unsigned long type)
{
    for (size_t i = 0; i < entries; ++i)
        if ((unsigned long)startup[i].a_type == type)
            return &startup[i];
    return NULL;
}

static void __attribute__((constructor)) read_startup_vector(void)
{
    int saved_errno = errno;
    int fd;
    size_t used = 0;
    const auxv_t *uid, *euid, *gid, *egid;

    /* Use non-cancellation-point syscalls during library initialization. */
    do {
        fd = syscall(SYS_open, "/proc/self/auxv", O_RDONLY, 0);
    } while (fd < 0 && errno == EINTR);
    if (fd >= 0) {
        while (used < sizeof(startup)) {
            ssize_t n = syscall(SYS_read, fd, (char *)startup + used,
                                sizeof(startup) - used);
            if (n < 0 && errno == EINTR) continue;
            if (n <= 0) break;
            used += n;
        }
        syscall(SYS_close, fd);
    }
    for (size_t i = 0; i < used / sizeof(*startup); ++i) {
        if (startup[i].a_type == AT_NULL) {
            entries = i;
            break;
        }
    }
    uid = entry(AT_SUN_RUID);
    euid = entry(AT_SUN_UID);
    gid = entry(AT_SUN_RGID);
    egid = entry(AT_SUN_GID);
    if (uid && euid && gid && egid) {
        startup_uid = (uid_t)uid->a_un.a_val;
        startup_gid = (gid_t)gid->a_un.a_val;
        secure_start = uid->a_un.a_val != euid->a_un.a_val ||
                       gid->a_un.a_val != egid->a_un.a_val;
    }
    errno = saved_errno;
}

int issetugid(void)
{
    return secure_start || startup_uid != getuid() || startup_uid != geteuid() ||
                           startup_gid != getgid() || startup_gid != getegid();
}

unsigned long getauxval(unsigned long type)
{
    const auxv_t *value = NULL;
    if (type == AT_SECURE)
        return secure_start;
    if (type == AT_CLKTCK) {
        long ticks = sysconf(_SC_CLK_TCK);
        if (ticks > 0) return (unsigned long)ticks;
    } else if (type >= AT_EXECFD && type <= AT_ENTRY) {
        value = entry(type);  /* common System V ELF tags */
    } else if (type >= 11 && type <= 14) {
        /* Linux UID, EUID, GID, EGID. The macro names conflict with vnode.h. */
        static const int ids[] = {AT_SUN_RUID, AT_SUN_UID, AT_SUN_RGID, AT_SUN_GID};
        value = entry(ids[type - 11]);
    } else if (type == AT_PLATFORM) {
        value = entry(AT_SUN_PLATFORM);
    } else if (type >= 2000) {
        value = entry(type);  /* native Solaris tag */
    }
    if (value) return (unsigned long)value->a_un.a_val;
    errno = ENOENT;
    return 0;
}
