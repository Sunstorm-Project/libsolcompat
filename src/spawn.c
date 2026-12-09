/* Solaris 7 spawn via fork/exec, with ordered file actions and an exec-error
 * pipe. No allocation or environment mutation is performed in the child.
 * Scheduling flags are rejected until target scheduling support is tested. */
#include <sys/types.h>
#include <sys/wait.h>
#include <sys/syscall.h>
#include <unistd.h>
#include <fcntl.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <limits.h>
#include <sched.h>
#include <pthread.h>
#include "solcompat/process.h"

static pthread_mutex_t spawn_fork_lock = PTHREAD_MUTEX_INITIALIZER;

enum action_kind { ACTION_OPEN, ACTION_CLOSE, ACTION_DUP2, ACTION_CHDIR, ACTION_FCHDIR };
struct spawn_action {
    enum action_kind kind;
    int fd, target, flags;
    mode_t mode;
    char *path;
};
#define SPAWN_FLAGS (POSIX_SPAWN_RESETIDS | POSIX_SPAWN_SETPGROUP | \
                     POSIX_SPAWN_SETSIGDEF | POSIX_SPAWN_SETSIGMASK | \
                     POSIX_SPAWN_SETSCHEDPARAM | POSIX_SPAWN_SETSCHEDULER)

int posix_spawnattr_init(posix_spawnattr_t *a) { memset(a, 0, sizeof(*a)); return 0; }
int posix_spawnattr_destroy(posix_spawnattr_t *a) { (void)a; return 0; }
int posix_spawnattr_setflags(posix_spawnattr_t *a, short flags) {
    if (flags & ~SPAWN_FLAGS) return EINVAL;
    a->__flags = flags; return 0;
}
int posix_spawnattr_getflags(const posix_spawnattr_t *a, short *v) { *v = a->__flags; return 0; }
int posix_spawnattr_setsigdefault(posix_spawnattr_t *a, const sigset_t *v) { a->__sd = *v; return 0; }
int posix_spawnattr_getsigdefault(const posix_spawnattr_t *a, sigset_t *v) { *v = a->__sd; return 0; }
int posix_spawnattr_setsigmask(posix_spawnattr_t *a, const sigset_t *v) { a->__ss = *v; return 0; }
int posix_spawnattr_getsigmask(const posix_spawnattr_t *a, sigset_t *v) { *v = a->__ss; return 0; }
int posix_spawnattr_setpgroup(posix_spawnattr_t *a, pid_t v) { a->__pgrp = v; return 0; }
int posix_spawnattr_getpgroup(const posix_spawnattr_t *a, pid_t *v) { *v = a->__pgrp; return 0; }
int posix_spawnattr_setschedpolicy(posix_spawnattr_t *a, int v) {
    if (v != SCHED_OTHER && v != SCHED_FIFO && v != SCHED_RR) return EINVAL;
    a->__policy = v; return 0;
}
int posix_spawnattr_getschedpolicy(const posix_spawnattr_t *a, int *v) { *v = a->__policy; return 0; }
int posix_spawnattr_setschedparam(posix_spawnattr_t *a, const struct sched_param *v) {
    a->__sp = v->sched_priority; return 0;
}
int posix_spawnattr_getschedparam(const posix_spawnattr_t *a, struct sched_param *v) {
    memset(v, 0, sizeof(*v)); v->sched_priority = a->__sp; return 0;
}

int posix_spawn_file_actions_init(posix_spawn_file_actions_t *a) {
    memset(a, 0, sizeof(*a)); return 0;
}
int posix_spawn_file_actions_destroy(posix_spawn_file_actions_t *a) {
    struct spawn_action *actions = a->__actions;
    int i;
    for (i = 0; i < a->__used; ++i) free(actions[i].path);
    free(actions); memset(a, 0, sizeof(*a)); return 0;
}
static int valid_action_fd(int fd) {
    long maxfd = sysconf(_SC_OPEN_MAX);
    return fd >= 0 && (maxfd < 0 || fd < maxfd);
}
static int add_action(posix_spawn_file_actions_t *a, enum action_kind kind,
                      int fd, int target, const char *path, int flags, mode_t mode) {
    struct spawn_action *actions = a->__actions;
    char *owned = NULL;
    if (path && !(owned = strdup(path))) return ENOMEM;
    if (a->__used == a->__allocated) {
        int count;
        void *p;
        if (a->__allocated > INT_MAX / 2 ||
            (size_t)(a->__allocated ? a->__allocated * 2 : 8) >
            (size_t)-1 / sizeof(*actions)) { free(owned); return ENOMEM; }
        count = a->__allocated ? a->__allocated * 2 : 8;
        p = realloc(actions, (size_t)count * sizeof(*actions));
        if (!p) { free(owned); return ENOMEM; }
        actions = p; a->__actions = p; a->__allocated = count;
    }
    actions[a->__used].kind = kind;
    actions[a->__used].fd = fd;
    actions[a->__used].target = target;
    actions[a->__used].path = owned;
    actions[a->__used].flags = flags;
    actions[a->__used].mode = mode;
    ++a->__used; return 0;
}
int posix_spawn_file_actions_addopen(posix_spawn_file_actions_t *a, int fd,
                                    const char *path, int flags, mode_t mode) {
    if (!valid_action_fd(fd)) return EBADF;
    return add_action(a, ACTION_OPEN, fd, -1, path, flags, mode);
}
int posix_spawn_file_actions_addclose(posix_spawn_file_actions_t *a, int fd) {
    if (!valid_action_fd(fd)) return EBADF;
    return add_action(a, ACTION_CLOSE, fd, -1, NULL, 0, 0);
}
int posix_spawn_file_actions_adddup2(posix_spawn_file_actions_t *a, int fd, int target) {
    if (!valid_action_fd(fd) || !valid_action_fd(target)) return EBADF;
    return add_action(a, ACTION_DUP2, fd, target, NULL, 0, 0);
}
int posix_spawn_file_actions_addchdir(posix_spawn_file_actions_t *a, const char *path) {
    return add_action(a, ACTION_CHDIR, -1, -1, path, 0, 0);
}
int posix_spawn_file_actions_addfchdir(posix_spawn_file_actions_t *a, int fd) {
    if (!valid_action_fd(fd)) return EBADF;
    return add_action(a, ACTION_FCHDIR, fd, -1, NULL, 0, 0);
}
static int uses_fd(const posix_spawn_file_actions_t *a, int fd) {
    const struct spawn_action *v;
    int i;
    if (!a) return 0;
    v = a->__actions;
    for (i = 0; i < a->__used; ++i)
        if (v[i].fd == fd || v[i].target == fd) return 1;
    return 0;
}
static int apply_actions(const posix_spawn_file_actions_t *a) {
    const struct spawn_action *v;
    int i;
    if (!a) return 0;
    v = a->__actions;
    for (i = 0; i < a->__used; ++i) {
        int fd, bits;
        switch (v[i].kind) {
        case ACTION_OPEN:
            close(v[i].fd);
            fd = open(v[i].path, v[i].flags & ~O_CLOEXEC, v[i].mode);
            if (fd < 0) return errno;
            if (fd != v[i].fd) {
                int rc = dup2(fd, v[i].fd), error = errno;
                close(fd);
                if (rc < 0) return error;
            } else if ((v[i].flags & O_CLOEXEC) && fcntl(fd, F_SETFD, FD_CLOEXEC) < 0)
                return errno;
            break;
        case ACTION_CLOSE:
            if (close(v[i].fd) < 0 && errno != EBADF) return errno;
            break;
        case ACTION_DUP2:
            if (v[i].fd != v[i].target) {
                if (dup2(v[i].fd, v[i].target) < 0) return errno;
            } else {
                /* Spawn's same-fd dup2 action must clear close-on-exec. */
                bits = fcntl(v[i].fd, F_GETFD);
                if (bits < 0 || fcntl(v[i].fd, F_SETFD, bits & ~FD_CLOEXEC) < 0) return errno;
            }
            break;
        case ACTION_CHDIR:
            if (chdir(v[i].path) < 0) return errno;
            break;
        case ACTION_FCHDIR:
            if (fchdir(v[i].fd) < 0) return errno;
            break;
        }
    }
    return 0;
}
static int apply_attributes(const posix_spawnattr_t *a) {
    int signo;
    struct sigaction dfl;
    if (!a) return 0;
    if ((a->__flags & POSIX_SPAWN_RESETIDS) &&
        (setegid(getgid()) < 0 || seteuid(getuid()) < 0)) return errno;
    if ((a->__flags & POSIX_SPAWN_SETPGROUP) && setpgid(0, a->__pgrp) < 0) return errno;
    if (a->__flags & POSIX_SPAWN_SETSIGDEF) {
        memset(&dfl, 0, sizeof(dfl)); dfl.sa_handler = (__typeof__(dfl.sa_handler))SIG_DFL; sigemptyset(&dfl.sa_mask);
        for (signo = 1; signo < NSIG; ++signo)
            if (signo != SIGKILL && signo != SIGSTOP && sigismember(&a->__sd, signo) == 1 &&
                sigaction(signo, &dfl, NULL) < 0) {
                if (errno == EINVAL &&
                    (signo == SIGWAITING || signo == SIGLWP || signo == SIGCANCEL))
                    continue;
                return errno;
            }
    }
    if (a->__flags & POSIX_SPAWN_SETSIGMASK) {
        int error = pthread_sigmask(SIG_SETMASK, &a->__ss, NULL);
        if (error) return error;
    }
    return 0;
}
/* POSIX spawnp searches the caller's PATH, even with a different child env.
 * No /bin/sh fallback on ENOEXEC: spawnp must report an executable-format error. */
static void search_exec(const char *file, char *const argv[], char *const envp[], const char *path) {
    const char *end;
    size_t name_len = strlen(file);
    int access_error = 0, long_path = 0;
    char candidate[PATH_MAX];
    if (strchr(file, '/')) { execve(file, argv, envp); return; }
    if (!*file) { errno = ENOENT; return; }
    do {
        size_t len;
        end = strchr(path, ':'); len = end ? (size_t)(end - path) : strlen(path);
        if (len + name_len + 2 > sizeof(candidate)) { long_path = 1; }
        else {
            if (len) { memcpy(candidate, path, len); candidate[len++] = '/'; }
            memcpy(candidate + len, file, name_len + 1);
            execve(candidate, argv, envp);
            if (errno == EACCES) access_error = 1;
            else if (errno != ENOENT && errno != ENOTDIR) return;
        }
        if (end) path = end + 1;
    } while (end);
    errno = access_error ? EACCES : long_path ? ENAMETOOLONG : ENOENT;
}
static int spawn_common(pid_t *pid, const char *file,
                         const posix_spawn_file_actions_t *actions,
                         const posix_spawnattr_t *attr, char *const argv[],
                         char *const envp[], int search) {
    int p[2], child_error = 0, status, result;
    ssize_t n; size_t got = 0;
    pid_t child;
    sigset_t inherited_mask;
    const char *path = getenv("PATH");
    if (!path) path = "/usr/bin:/bin";
    if (attr && (attr->__flags & ~SPAWN_FLAGS)) return EINVAL;
    if (attr && (attr->__flags & (POSIX_SPAWN_SETSCHEDPARAM | POSIX_SPAWN_SETSCHEDULER)))
        return ENOTSUP;
    /* libc's pthread_sigmask stub also leaves output untouched when
     * libpthread is absent. Seed from the native mask, then let a real
     * thread library replace it with the caller's user-thread mask. */
    if (syscall(SYS_sigprocmask, SIG_SETMASK, NULL, &inherited_mask) < 0)
        return errno;
    result = pthread_sigmask(SIG_SETMASK, NULL, &inherited_mask);
    if (result) return result;
    /* Solaris 7 has no atomic pipe2(O_CLOEXEC). Serialize our own
     * pipe/fcntl/fork window so concurrent spawns cannot inherit a
     * temporarily unprotected error writer and hold another spawn open. */
    result = pthread_mutex_lock(&spawn_fork_lock);
    if (result) return result;
    if (pipe(p) < 0) {
        result = errno; pthread_mutex_unlock(&spawn_fork_lock); return result;
    }
    /* Keep our private error fd away from all action operands. Otherwise a
     * close/open action could hide errors or an invalid dup source could
     * accidentally become valid because we opened the pipe there. */
    while (uses_fd(actions, p[1])) {
        int next = fcntl(p[1], F_DUPFD, p[1] + 1);
        if (next < 0) {
            result = errno; close(p[0]); close(p[1]);
            pthread_mutex_unlock(&spawn_fork_lock); return result;
        }
        close(p[1]); p[1] = next;
    }
    if (fcntl(p[1], F_SETFD, FD_CLOEXEC) < 0) {
        result = errno; close(p[0]); close(p[1]);
        pthread_mutex_unlock(&spawn_fork_lock); return result;
    }
    /* Solaris 7 fork() clones every thread when linked with libthread. */
    child = fork1();
    if (child < 0) {
        result = errno; close(p[0]); close(p[1]);
        pthread_mutex_unlock(&spawn_fork_lock); return result;
    }
    if (child == 0) {
        const char *bytes; size_t sent = 0;
        close(p[0]);
        child_error = apply_attributes(attr);
        /* Solaris 7 libpthread keeps a user-level thread mask. Its mask
         * setter alone does not install the kernel mask inherited by exec.
         * Commit the selected mask to the verified Solaris 7 syscall too. */
        if (!child_error && syscall(SYS_sigprocmask, SIG_SETMASK,
                attr && (attr->__flags & POSIX_SPAWN_SETSIGMASK) ? &attr->__ss : &inherited_mask,
                NULL) < 0)
            child_error = errno;
        if (!child_error) child_error = apply_actions(actions);
        if (!child_error) {
            if (search) search_exec(file, argv, envp, path);
            else execve(file, argv, envp);
            child_error = errno;
        }
        bytes = (const char *)&child_error;
        while (sent < sizeof child_error) {
            n = write(p[1], bytes + sent, sizeof child_error - sent);
            if (n < 0 && errno == EINTR) continue;
            if (n <= 0) break;
            sent += (size_t)n;
        }
        _exit(127);
    }
    close(p[1]);
    pthread_mutex_unlock(&spawn_fork_lock);
    while (got < sizeof child_error) {
        n = read(p[0], (char *)&child_error + got, sizeof child_error - got);
        if (n < 0 && errno == EINTR) continue;
        if (n < 0) { result = errno; close(p[0]); return result; }
        if (!n) break;
        got += (size_t)n;
    }
    close(p[0]);
    if (got) {
        while (waitpid(child, &status, 0) < 0 && errno == EINTR) {}
        return got == sizeof child_error ? child_error : EIO;
    }
    if (pid) *pid = child;
    return 0;
}
int posix_spawn(pid_t *pid, const char *path, const posix_spawn_file_actions_t *actions,
                 const posix_spawnattr_t *attr, char *const argv[], char *const envp[]) {
    int saved = errno, rc = spawn_common(pid, path, actions, attr, argv, envp, 0);
    errno = saved; return rc;
}
int posix_spawnp(pid_t *pid, const char *file, const posix_spawn_file_actions_t *actions,
                  const posix_spawnattr_t *attr, char *const argv[], char *const envp[]) {
    int saved = errno, rc = spawn_common(pid, file, actions, attr, argv, envp, 1);
    errno = saved; return rc;
}
