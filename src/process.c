/*
 * process.c — Missing process/pipe functions for Solaris 7
 *
 * daemon, err/warn family, pipe2, dup3, mkostemp, posix_spawn
 */

#include <stdarg.h>   /* __gnuc_va_list used by Solaris 7 stdio.h prototypes */
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <signal.h>
#include <limits.h>
#include <poll.h>   /* poll(NULL, 0, ms) — dependency-free sleep for rwlock timed waits */

#include "solcompat/process.h"

extern int solcompat_snprintf(char *, size_t, const char *, ...);

/* Forward declaration — defined below */
static const char *getprogname(void);

int
daemon(int nochdir, int noclose)
{
    pid_t pid;
    int fd;

    pid = fork();
    if (pid < 0)
        return -1;
    if (pid > 0)
        _exit(0);  /* Parent exits */

    /* Child becomes session leader */
    if (setsid() < 0)
        return -1;

    if (!nochdir)
        chdir("/");

    if (!noclose) {
        fd = open("/dev/null", O_RDWR);
        if (fd >= 0) {
            dup2(fd, 0);
            dup2(fd, 1);
            dup2(fd, 2);
            if (fd > 2)
                close(fd);
        }
    }

    return 0;
}

void
err(int eval, const char *fmt, ...)
{
    va_list ap;
    int saved_errno = errno;

    fprintf(stderr, "%s: ", getprogname() ? getprogname() : "");
    if (fmt) {
        va_start(ap, fmt);
        vfprintf(stderr, fmt, ap);
        va_end(ap);
        fprintf(stderr, ": ");
    }
    fprintf(stderr, "%s\n", strerror(saved_errno));
    exit(eval);
}

void
errx(int eval, const char *fmt, ...)
{
    va_list ap;

    fprintf(stderr, "%s: ", getprogname() ? getprogname() : "");
    if (fmt) {
        va_start(ap, fmt);
        vfprintf(stderr, fmt, ap);
        va_end(ap);
    }
    fprintf(stderr, "\n");
    exit(eval);
}

void
warn(const char *fmt, ...)
{
    va_list ap;
    int saved_errno = errno;

    fprintf(stderr, "%s: ", getprogname() ? getprogname() : "");
    if (fmt) {
        va_start(ap, fmt);
        vfprintf(stderr, fmt, ap);
        va_end(ap);
        fprintf(stderr, ": ");
    }
    fprintf(stderr, "%s\n", strerror(saved_errno));
}

void
warnx(const char *fmt, ...)
{
    va_list ap;

    fprintf(stderr, "%s: ", getprogname() ? getprogname() : "");
    if (fmt) {
        va_start(ap, fmt);
        vfprintf(stderr, fmt, ap);
        va_end(ap);
    }
    fprintf(stderr, "\n");
}

/*
 * getprogname — Solaris 7 doesn't have it, but we can use
 * getexecname() which is available since Solaris 2.4
 */
static const char *
getprogname(void)
{
    extern const char *getexecname(void);
    const char *p = getexecname();
    const char *slash;

    if (!p)
        return "unknown";
    slash = strrchr(p, '/');
    return slash ? slash + 1 : p;
}

int
pipe2(int pipefd[2], int flags)
{
    int ends[2], i, error;

    if (flags & ~(O_NONBLOCK | O_CLOEXEC)) {
        errno = EINVAL;
        return -1;
    }
    if (!pipefd) {
        errno = EFAULT;
        return -1;
    }
    if (pipe(ends) < 0)
        return -1;
    for (i = 0; i < 2; ++i) {
        if (flags & O_NONBLOCK) {
            int status = fcntl(ends[i], F_GETFL);
            if (status < 0 || fcntl(ends[i], F_SETFL, status | O_NONBLOCK) < 0)
                goto fail;
        }
        if ((flags & O_CLOEXEC) && fcntl(ends[i], F_SETFD, FD_CLOEXEC) < 0)
            goto fail;
    }
    pipefd[0] = ends[0];
    pipefd[1] = ends[1];
    return 0;

fail:
    error = errno;
    close(ends[0]);
    close(ends[1]);
    errno = error;
    return -1;
}

int
dup3(int oldfd, int newfd, int flags)
{
    int ret;

    if (oldfd == newfd || (flags & ~O_CLOEXEC)) {
        errno = EINVAL;
        return -1;
    }

    ret = dup2(oldfd, newfd);
    if (ret < 0)
        return -1;

    if ((flags & O_CLOEXEC) && fcntl(newfd, F_SETFD, FD_CLOEXEC) < 0) {
        int error = errno;
        close(newfd);
        errno = error;
        return -1;
    }

    return ret;
}

int
mkostemp(char *tmpl, int flags)
{
    int fd = mkstemp(tmpl);
    if (fd < 0)
        return -1;

    if (flags & O_CLOEXEC)
        fcntl(fd, F_SETFD, FD_CLOEXEC);
    if (flags & O_APPEND)
        fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) | O_APPEND);

    return fd;
}

/*
 * fork/exec spawn with ordered file actions and supported attributes.
 * Unsupported attribute flags fail explicitly before creating a child.
 */

static void
exec_candidate(const char *path, char *const argv[], char *const envp[], int shell_fallback)
{
    size_t n = 0, tail;
    char **args;
    int error;

    execve(path, argv, envp);
    if (!shell_fallback || errno != ENOEXEC)
        return;
    while (argv[n])
        ++n;
    tail = n ? n - 1 : 0;
    if (tail > (size_t)-1 / sizeof(*args) - 3) {
        errno = E2BIG;
        return;
    }
    args = malloc((tail + 3) * sizeof(*args));
    if (!args)
        return;
    args[0] = "/bin/sh";
    args[1] = (char *)path;
    if (tail)
        memcpy(args + 2, argv + 1, tail * sizeof(*args));
    args[tail + 2] = NULL;
    execve(args[0], args, envp);
    error = errno;
    free(args);
    errno = error;
}

static void
search_exec(const char *file, const char *path, char *const argv[],
    char *const envp[], int shell_fallback)
{
    const char *start, *end;
    char candidate[PATH_MAX];
    size_t dirlen, filelen = strlen(file);
    int access_error = 0;
    if (!filelen) {
        errno = ENOENT;
        return;
    }
    if (strchr(file, '/')) {
        exec_candidate(file, argv, envp, shell_fallback);
        return;
    }
    if (!path)
        path = "/usr/bin:/bin";
    start = path;
    for (;;) {
        end = strchr(start, ':');
        dirlen = end ? (size_t)(end-start) : strlen(start);
        if (dirlen + (dirlen ? 1 : 0) + filelen + 1 <= sizeof(candidate)) {
            if (dirlen) {
                memcpy(candidate, start, dirlen);
                candidate[dirlen++] = '/';
            }
            memcpy(candidate+dirlen, file, filelen+1);
            exec_candidate(candidate, argv, envp, shell_fallback);
            if (errno == EACCES)
                access_error = EACCES;
            else if (errno != ENOENT && errno != ENOTDIR)
                return;
        }
        if (!end)
            break;
        start = end+1;
    }
    errno = access_error ? access_error : ENOENT;
}

int
execvpe(const char *filename, char *const argv[], char *const envp[])
{
    search_exec(filename, getenv("PATH"), argv, envp, 1);
    return -1;
}

/*
 * getgrouplist — get list of groups a user belongs to.
 *
 * Solaris 7 has getgrent() but not getgrouplist() (BSD/POSIX.1-2008).
 * We iterate through the group database checking membership.
 *
 * group is the user's primary GID (always included in the result).
 * On entry, *ngroups is the size of groups[]. On return, *ngroups is
 * set to the actual count. Returns -1 if groups[] is too small.
 */
#include <grp.h>

int
getgrouplist(const char *user, gid_t group, gid_t *groups, int *ngroups)
{
    struct group *grp_entry;
    int max_groups = *ngroups;
    int group_count = 0;
    int member_index;
    int result = 0;

    /* Always include the primary group */
    if (group_count < max_groups)
        groups[group_count] = group;
    group_count++;

    /* Scan the group database for supplementary memberships */
    setgrent();
    while ((grp_entry = getgrent()) != NULL) {
        /* Skip if this is the primary group (already added) */
        if (grp_entry->gr_gid == group)
            continue;

        /* Check if user is a member of this group */
        for (member_index = 0; grp_entry->gr_mem[member_index] != NULL;
             member_index++) {
            if (strcmp(grp_entry->gr_mem[member_index], user) == 0) {
                if (group_count < max_groups)
                    groups[group_count] = grp_entry->gr_gid;
                group_count++;
                break;
            }
        }
    }
    endgrent();

    if (group_count > max_groups)
        result = -1;

    *ngroups = group_count;
    return result;
}

/* ==================================================================
 * pthread_spinlock emulation — maps spin to mutex. Correct under
 * POSIX semantics; trades the perf characteristic of a true spin
 * for portability. All 5 functions return pthread_mutex_* return
 * codes directly.
 * ================================================================== */

#include <pthread.h>

int
pthread_spin_init(pthread_spinlock_t *lock, int pshared)
{
    pthread_mutexattr_t attr;
    int rv;
    if (pshared != PTHREAD_PROCESS_PRIVATE) return ENOTSUP;
    if ((rv = pthread_mutexattr_init(&attr)) != 0)
        return rv;
    rv = pthread_mutex_init(&lock->_m, &attr);
    pthread_mutexattr_destroy(&attr);
    return rv;
}

int pthread_spin_destroy(pthread_spinlock_t *lock) { return pthread_mutex_destroy(&lock->_m); }
int pthread_spin_lock(pthread_spinlock_t *lock)    { return pthread_mutex_lock(&lock->_m); }
int pthread_spin_trylock(pthread_spinlock_t *lock) { return pthread_mutex_trylock(&lock->_m); }
int pthread_spin_unlock(pthread_spinlock_t *lock)  { return pthread_mutex_unlock(&lock->_m); }

/* Timed locks are not cancellation points. Use the kernel poll directly
 * for a short sleep and retry interrupted waits against CLOCK_REALTIME. */
static int timed_lock_wait(const struct timespec *deadline)
{
    struct timespec now;
    long long remaining;
    int delay;
    if (!deadline || deadline->tv_nsec < 0 || deadline->tv_nsec >= 1000000000L)
        return EINVAL;
    if (clock_gettime(CLOCK_REALTIME, &now) < 0)
        return errno;
    remaining = ((long long)deadline->tv_sec - now.tv_sec) * 1000000000LL +
                deadline->tv_nsec - now.tv_nsec;
    if (remaining <= 0)
        return ETIMEDOUT;
    delay = remaining >= 10000000 ? 10 : (int)((remaining + 999999) / 1000000);
    if (syscall(SYS_poll, NULL, 0, delay) < 0 && errno != EINTR)
        return errno;
    return 0;
}

int pthread_mutex_timedlock(pthread_mutex_t *mutex, const struct timespec *deadline)
{
    int rc;
    while ((rc = pthread_mutex_trylock(mutex)) == EBUSY) {
        rc = timed_lock_wait(deadline);
        if (rc)
            break;
    }
    return rc;
}

static int
rwlock_timed_common(pthread_rwlock_t *rwlock,
                    const struct timespec *deadline,
                    int (*try_lock)(pthread_rwlock_t *))
{
    int rc;
    while ((rc = try_lock(rwlock)) == EBUSY) {
        rc = timed_lock_wait(deadline);
        if (rc)
            break;
    }
    return rc;
}

int
pthread_rwlock_timedrdlock(pthread_rwlock_t *rwlock, const struct timespec *abs_timeout)
{
    return rwlock_timed_common(rwlock, abs_timeout, pthread_rwlock_tryrdlock);
}

int
pthread_rwlock_timedwrlock(pthread_rwlock_t *rwlock, const struct timespec *abs_timeout)
{
    return rwlock_timed_common(rwlock, abs_timeout, pthread_rwlock_trywrlock);
}

/* ==================================================================
 * Robust-mutex stubs — libsolcompat has no real robust mutex support.
 * Only the default stalled mode is available on Solaris 7.
 * ================================================================== */

int
pthread_mutexattr_setrobust(pthread_mutexattr_t *attr, int robustness)
{
    (void)attr;
    if (robustness == PTHREAD_MUTEX_ROBUST)
        return ENOTSUP;
    if (robustness != PTHREAD_MUTEX_STALLED)
        return EINVAL;
    return 0;
}

int
pthread_mutexattr_getrobust(const pthread_mutexattr_t *attr, int *robustness)
{
    (void)attr;
    if (robustness == NULL)
        return EINVAL;
    *robustness = PTHREAD_MUTEX_STALLED;
    return 0;
}

int
pthread_mutex_consistent(pthread_mutex_t *mutex)
{
    (void)mutex;
    /* Stalled mutexes can't go inconsistent; return EINVAL per POSIX
     * "The mutex object referenced by mutex is not protecting a
     * consistent state". gnulib treats EINVAL as "no-op OK". */
    return EINVAL;
}

/* ==================================================================
 * copy_file_range — Linux 4.5 syscall stub returning -1/ENOSYS.
 * gnulib's copy-file-range.c module, when linked, provides a fallback
 * using read()/write(). Our stub ensures configure probes compile.
 * ================================================================== */

ssize_t
copy_file_range(int fd_in, off_t *off_in,
                int fd_out, off_t *off_out,
                size_t len, unsigned int flags)
{
    (void)fd_in; (void)off_in; (void)fd_out; (void)off_out;
    (void)len; (void)flags;
    errno = ENOSYS;
    return -1;
}

/* ==================================================================
 * fallocate — Linux syscall stub. Packages that use it are expected
 * to fall back to posix_fallocate (which libsolcompat does implement
 * in filesystem.c).
 * ================================================================== */

int
fallocate(int fd, int mode, off_t offset, off_t len)
{
    (void)fd; (void)mode; (void)offset; (void)len;
    errno = ENOSYS;
    return -1;
}

/* ==================================================================
 * prlimit — Linux per-pid resource limit syscall. Solaris 7 has
 * getrlimit/setrlimit (current process only). Stub returns ENOSYS;
 * Python/glib/sudo callers are guarded by HAVE_PRLIMIT.
 * ================================================================== */

struct rlimit;  /* forward-declared; sys/resource.h provides definition */

int
prlimit(pid_t pid, int resource, const struct rlimit *new_limit, struct rlimit *old_limit)
{
    (void)pid; (void)resource; (void)new_limit; (void)old_limit;
    errno = ENOSYS;
    return -1;
}

/* ==================================================================
 * ucred_t — Solaris 10 process-credentials API.  Solaris 7 lacks it,
 * so we synthesise the "current process" credentials from getuid/
 * getgid/getpid.  Socket-peer credentials (ucred_get on a peer fd)
 * are NOT supported — Solaris 7 has no SCM_UCRED equivalent — so
 * consumers with fd arguments get NULL + ENOSYS.
 * ================================================================== */

#include <sys/resource.h>

struct _sol_ucred_s {
    pid_t pid;
    uid_t euid, ruid, suid;
    gid_t egid, rgid, sgid;
    int   ngroups;
    gid_t groups[NGROUPS_MAX];
};

typedef struct _sol_ucred_s _sol_ucred_t;

static size_t
_sol_ucred_size_impl(void)
{
    return sizeof(struct _sol_ucred_s);
}

size_t
ucred_size(void)
{
    return _sol_ucred_size_impl();
}

void *
ucred_get(pid_t pid)
{
    struct _sol_ucred_s *c;
    int n;

    /* We can only report the CURRENT process's credentials.  Solaris 7
     * getuid/getgid give you self-creds; there's no safe way to query
     * a different pid's creds from userspace without setuid. */
    if (pid != -1 && pid != getpid()) {
        errno = ENOSYS;
        return NULL;
    }
    c = (struct _sol_ucred_s *)malloc(sizeof(*c));
    if (c == NULL)
        return NULL;
    c->pid  = getpid();
    c->euid = geteuid();
    c->ruid = getuid();
    c->suid = c->euid;   /* Solaris 7 has no saved-uid separately accessible */
    c->egid = getegid();
    c->rgid = getgid();
    c->sgid = c->egid;
    n = getgroups(NGROUPS_MAX, c->groups);
    c->ngroups = (n < 0) ? 0 : n;
    return c;
}

void
ucred_free(void *ucred)
{
    free(ucred);
}

uid_t  ucred_geteuid(const void *u) { return u ? ((const _sol_ucred_t*)u)->euid : (uid_t)-1; }
uid_t  ucred_getruid(const void *u) { return u ? ((const _sol_ucred_t*)u)->ruid : (uid_t)-1; }
uid_t  ucred_getsuid(const void *u) { return u ? ((const _sol_ucred_t*)u)->suid : (uid_t)-1; }
gid_t  ucred_getegid(const void *u) { return u ? ((const _sol_ucred_t*)u)->egid : (gid_t)-1; }
gid_t  ucred_getrgid(const void *u) { return u ? ((const _sol_ucred_t*)u)->rgid : (gid_t)-1; }
gid_t  ucred_getsgid(const void *u) { return u ? ((const _sol_ucred_t*)u)->sgid : (gid_t)-1; }
pid_t  ucred_getpid(const void *u)  { return u ? ((const _sol_ucred_t*)u)->pid  : (pid_t)-1; }

int
ucred_getgroups(const void *u, const gid_t **groups)
{
    if (u == NULL) {
        errno = EINVAL;
        return -1;
    }
    {
        const struct _sol_ucred_s *c = (const struct _sol_ucred_s *)u;
        if (groups != NULL)
            *groups = c->groups;
        return c->ngroups;
    }
}

/* getpeerucred — Solaris 10 socket-peer credential API.
 * Solaris 7 has no SCM_UCRED ancillary data and no /proc/self/psinfo/ucred
 * field, so there is no safe userland way to obtain a peer's credentials
 * across a socket. Return -1 with errno=ENOTSUP; callers (glib's
 * gcredentials, libdbus, etc.) already have a SO_PEERCRED / getpeereid
 * fallback they use when the primary Solaris path fails. */
int
getpeerucred(int fd, void **ucred)
{
    (void)fd;
    if (ucred != NULL)
        *ucred = NULL;
    errno = ENOTSUP;
    return -1;
}
