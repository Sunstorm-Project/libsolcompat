/* Solaris 7 integration checks for the second audit pass. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <signal.h>
#include <pthread.h>
#include <spawn.h>
#include <sched.h>
#include <sys/wait.h>
#include <sys/syscall.h>
#include <stdint.h>
#include <solcompat/math_ext.h>
#include <solcompat/stdio_ext.h>

static const char *self;
static char library_env[4096], self_path[4096];
/* Solaris libc's pthread_sigmask stub does not fill its output without
 * libpthread. Query the native mask first, then the user-thread mask. */
static int get_mask(sigset_t *mask) {
    if (syscall(SYS_sigprocmask, SIG_SETMASK, NULL, mask) < 0) return errno;
    return pthread_sigmask(SIG_SETMASK, NULL, mask);
}
static int set_mask(const sigset_t *mask) {
    if (syscall(SYS_sigprocmask, SIG_SETMASK, mask, NULL) < 0) return errno;
    return pthread_sigmask(SIG_SETMASK, mask, NULL);
}
static int wait_ok(pid_t p) { int s; return waitpid(p, &s, 0) != p || !WIFEXITED(s) || WEXITSTATUS(s); }
static int spawned_fd(void) {
    int p[2], rc; pid_t child; char b[4] = {0};
    posix_spawn_file_actions_t a;
    char *args[] = {(char *)self, "--fd", NULL};
    char *env[] = {library_env, "AUDIT_CHILD=yes", NULL};
    if (pipe(p)) return 1;
    posix_spawn_file_actions_init(&a);
    rc = posix_spawn_file_actions_adddup2(&a, p[1], 20);
    if (!rc) rc = posix_spawn_file_actions_addclose(&a, p[0]);
    if (!rc && p[1] != 20) rc = posix_spawn_file_actions_addclose(&a, p[1]);
    if (!rc) rc = posix_spawn(&child, self, &a, NULL, args, env);
    posix_spawn_file_actions_destroy(&a); close(p[1]);
    if (rc) { close(p[0]); return 1; }
    rc = read(p[0], b, sizeof b); close(p[0]);
    return wait_ok(child) || rc != 2 || memcmp(b, "ok", 2);
}
static int spawned_open(void) {
    char path[] = "/tmp/solcompat-action-XXXXXX", mutable[128], b[3] = {0};
    char *args[] = {(char *)self, "--fd", NULL}; char *env[] = {library_env, "AUDIT_CHILD=yes", NULL};
    int fd = mkstemp(path), rc; pid_t child;
    posix_spawn_file_actions_t a;
    if (fd < 0) return 1; close(fd);
    strcpy(mutable, path);
    posix_spawn_file_actions_init(&a);
    rc = posix_spawn_file_actions_addopen(&a, 20, mutable, O_WRONLY|O_TRUNC, 0600);
    mutable[0] = '\0'; /* The action must own a copy. */
    if (!rc) rc = posix_spawn(&child, self, &a, NULL, args, env);
    posix_spawn_file_actions_destroy(&a);
    if (!rc) rc = wait_ok(child);
    fd = open(path, O_RDONLY); unlink(path);
    if (fd < 0) return 1;
    if (read(fd, b, 3) != 2 || memcmp(b, "ok", 2)) rc = 1;
    close(fd); return rc != 0;
}
static int spawned_attributes(void) {
    posix_spawnattr_t a; sigset_t mask, defaults; pid_t child;
    struct sigaction old, ignored; int rc;
    char *args[] = {(char *)self, "--attributes", NULL}; char *env[] = {library_env, NULL};
    memset(&ignored, 0, sizeof ignored); ignored.sa_handler = (__typeof__(ignored.sa_handler))SIG_IGN; sigemptyset(&ignored.sa_mask);
    sigaction(SIGUSR2, &ignored, &old);
    sigemptyset(&mask); sigaddset(&mask, SIGUSR1);
    sigemptyset(&defaults); sigaddset(&defaults, SIGUSR2);
    posix_spawnattr_init(&a);
    posix_spawnattr_setsigmask(&a, &mask); posix_spawnattr_setsigdefault(&a, &defaults);
    posix_spawnattr_setpgroup(&a, 0);
    posix_spawnattr_setflags(&a, POSIX_SPAWN_SETSIGMASK|POSIX_SPAWN_SETSIGDEF|POSIX_SPAWN_SETPGROUP);
    rc = posix_spawn(&child, self, NULL, &a, args, env);
    sigaction(SIGUSR2, &old, NULL); posix_spawnattr_destroy(&a);
    if (rc) { fprintf(stderr, "attribute spawn error=%d\n", rc); return 1; }
    return wait_ok(child);
}
static int spawn_failure(void) {
    pid_t child = -123; char *args[] = {"absent", NULL}; char *env[] = {library_env, NULL};
    int rc = posix_spawn(&child, "/no/such/solcompat-executable", NULL, NULL, args, env);
    if (!rc) wait_ok(child);
    return rc != ENOENT || child != -123;
}
static int spawn_badfd(void) {
    posix_spawn_file_actions_t a; int rc;
    posix_spawn_file_actions_init(&a);
    rc = posix_spawn_file_actions_adddup2(&a, -1, 20);
    posix_spawn_file_actions_destroy(&a);
    return rc != EBADF;
}
static int spawn_cwd(void) {
    posix_spawn_file_actions_t a; pid_t child; int rc, fd;
    char *args[] = {(char *)self, "--cwd", NULL}; char *env[] = {library_env, NULL};
    fd = open("/tmp", O_RDONLY); if (fd < 0) return 1;
    posix_spawn_file_actions_init(&a);
    rc = posix_spawn_file_actions_addchdir(&a, "/");
    if (!rc) rc = posix_spawn_file_actions_addfchdir(&a, fd);
    if (!rc) rc = posix_spawn(&child, self, &a, NULL, args, env);
    close(fd); posix_spawn_file_actions_destroy(&a);
    return rc || wait_ok(child);
}
static int spawn_search(void) {
    pid_t child; int rc; char *old = getenv("PATH"); char *copy = old ? strdup(old) : NULL;
    char *args[] = {"true", NULL}; char *env[] = {library_env, "PATH=/no/such/directory", NULL};
    setenv("PATH", "/usr/bin:/bin", 1);
    rc = posix_spawnp(&child, "true", NULL, NULL, args, env);
    if (copy) { setenv("PATH", copy, 1); free(copy); } else unsetenv("PATH");
    return rc || wait_ok(child);
}
static int cond_clock(void) {
    pthread_condattr_t a; int rc;
    pthread_condattr_init(&a);
    rc = pthread_condattr_setclock(&a, 4);
    pthread_condattr_destroy(&a);
    return rc != EINVAL;
}
static int robust_attribute(void) {
    pthread_mutexattr_t a; int rc;
    pthread_mutexattr_init(&a); rc = pthread_mutexattr_setrobust(&a, PTHREAD_MUTEX_ROBUST);
    pthread_mutexattr_destroy(&a);
    if (rc != ENOTSUP) fprintf(stderr, "robust=%d rc=%d expected=%d\n", PTHREAD_MUTEX_ROBUST, rc, ENOTSUP);
    return rc != ENOTSUP;
}
static int next_float(void) {
    union {float f; uint32_t bits;} u;
    volatile float one = 1.0f;
    u.f = nextafterf(one, 2.0f); if (u.bits != UINT32_C(0x3f800001)) return 1;
    u.f = nextafterf(0.0f, -1.0f); if (u.bits != UINT32_C(0x80000001)) return 1;
    u.f = nextafterf(-1.0f, -2.0f); if (u.bits != UINT32_C(0xbf800001)) return 1;
    u.f = nextafterf(0.0f, -0.0f); return u.bits != UINT32_C(0x80000000);
}
static int toward_precision(void) {
    volatile long double target = 1.0L + 0x1p-60L;
    union {float f; uint32_t bits;} u;
    u.f = nexttowardf(1.0f, target);
    return u.bits != UINT32_C(0x3f800001) || nexttoward(1.0, target) <= 1.0;
}
static int memstream_gap(void) {
    char *buf = NULL; size_t size = 0; unsigned i;
    FILE *f = open_memstream(&buf, &size);
    if (!f) return 1;
    if (fwrite("abc", 1, 3, f) != 3 || fseek(f, 8, SEEK_SET) || fflush(f)) return 1;
    if (size != 8 || memcmp(buf, "abc", 3) || ftell(f) != 8) return 1;
    for (i = 3; i < 8; ++i) if (buf[i] != 0) return 1;
    if (fputc('z', f) == EOF || fflush(f) || size != 9) return 1;
    for (i = 3; i < 8; ++i) if (buf[i] != 0) return 1;
    if (buf[8] != 'z' || fclose(f)) return 1;
    free(buf); return 0;
}
static int memstream_update(void) {
    char b[8] = "abc"; FILE *f = fmemopen(b, sizeof b, "r+");
    if (!f || fgetc(f) != 'a' || fseek(f, 1, SEEK_SET) || fputc('X', f) == EOF || fclose(f)) return 1;
    return b[0] != 'a' || b[1] != 'X';
}
static int memstream_owned(void) {
    char b[4] = {0}; FILE *f = fmemopen(NULL, 16, "w+");
    if (!f || fputs("abc", f) < 0 || fflush(f) || fseek(f, 0, SEEK_SET) || fread(b, 1, 3, f) != 3 || fclose(f)) return 1;
    return strcmp(b, "abc") != 0;
}
static int memstream_full(void) {
    char b[4]; FILE *f = fmemopen(b, sizeof b, "w");
    if (!f || fputs("abcd", f) < 0 || fflush(f) || fclose(f)) return 1;
    return memcmp(b, "abc\0", 4) != 0;
}
static int memstream_global_flush(void) {
    char *p = NULL; size_t n = 0; FILE *f = open_memstream(&p, &n);
    if (!f || fputs("global", f) < 0 || fflush(NULL)) return 1;
    if (!p || n != 6 || strcmp(p, "global")) return 1;
    if (fclose(f)) return 1;
    free(p); return 0;
}
static int memstream_overflow(void) {
    char b[4]; FILE *f = fmemopen(b, sizeof b, "w"); int result;
    if (!f || fputs("abcdef", f) < 0) return 1;
    errno = 0;
    result = fflush(f) != EOF || errno != ENOSPC || !ferror(f) || b[3] != 0;
    fclose(f); return result;
}
static int spawn_same_fd(void) {
    posix_spawn_file_actions_t a; int p[2], rc; pid_t child; char b[3] = {0};
    char *args[] = {(char *)self, "--fd", NULL}; char *env[] = {library_env, "AUDIT_CHILD=yes", NULL};
    if (pipe(p) || dup2(p[1], 20) < 0) return 1;
    if (p[1] != 20) close(p[1]);
    fcntl(20, F_SETFD, FD_CLOEXEC);
    posix_spawn_file_actions_init(&a);
    rc = posix_spawn_file_actions_adddup2(&a, 20, 20);
    if (!rc) rc = posix_spawn_file_actions_addclose(&a, p[0]);
    if (!rc) rc = posix_spawn(&child, self, &a, NULL, args, env);
    posix_spawn_file_actions_destroy(&a); close(20);
    if (rc) { close(p[0]); return 1; }
    rc = read(p[0], b, 3); close(p[0]);
    return wait_ok(child) || rc != 2 || memcmp(b, "ok", 2);
}
static int spawn_private_fd(void) {
    posix_spawn_file_actions_t a; int p[2], rc; pid_t child = -123;
    char *args[] = {(char *)self, "--fd", NULL}; char *env[] = {library_env, NULL};
    if (pipe(p)) return 1;
    close(p[1]);
    posix_spawn_file_actions_init(&a);
    rc = posix_spawn_file_actions_adddup2(&a, p[1], 20);
    if (!rc) rc = posix_spawn(&child, self, &a, NULL, args, env);
    posix_spawn_file_actions_destroy(&a); close(p[0]);
    if (!rc) wait_ok(child);
    return rc != EBADF || child != -123;
}
static int stack_attribute(void) {
    pthread_attr_t a; char *memory = malloc(65536); int set, get;
    void *address = (void *)1; size_t size = 123;
    if (!memory) return 1;
    pthread_attr_init(&a);
    set = pthread_attr_setstack(&a, memory, 65536);
    get = pthread_attr_getstack(&a, &address, &size);
    pthread_attr_destroy(&a); free(memory);
    return set != ENOTSUP || get != ENOTSUP || address != (void *)1 || size != 123;
}
static int shared_spin(void) {
    pthread_spinlock_t lock; int rc = pthread_spin_init(&lock, PTHREAD_PROCESS_SHARED);
    if (!rc) pthread_spin_destroy(&lock);
    return rc != ENOTSUP;
}
static int spawn_inherited_mask(void) {
    sigset_t mask, old; pid_t child; int rc;
    char *args[] = {(char *)self, "--inherited", NULL}; char *env[] = {library_env, NULL};
    sigemptyset(&mask); sigaddset(&mask, SIGUSR1);
    if (get_mask(&old) || set_mask(&mask)) return 1;
    rc = posix_spawn(&child, self, NULL, NULL, args, env);
    set_mask(&old);
    return rc || wait_ok(child);
}
static int update_read_preserved(void) {
    char b[8] = "abcdef", expected[8]; FILE *f;
    memcpy(expected, b, sizeof b);
    f = fmemopen(b, sizeof b, "r+");
    if (!f || fgetc(f) != 'a' || fflush(f) || fclose(f)) return 1;
    return memcmp(b, expected, sizeof b) != 0;
}
static int scheduling_attributes(void) {
    posix_spawnattr_t a; struct sched_param p, result; int policy, rc; pid_t child = -123;
    char *args[] = {"true", NULL}; char *env[] = {library_env, NULL};
    posix_spawnattr_init(&a); memset(&p, 0, sizeof p); p.sched_priority = 17;
    if (posix_spawnattr_setschedpolicy(&a, SCHED_FIFO) || posix_spawnattr_setschedparam(&a, &p)) return 1;
    memset(&result, 0, sizeof result);
    if (posix_spawnattr_getschedpolicy(&a, &policy) || posix_spawnattr_getschedparam(&a, &result) ||
        policy != SCHED_FIFO || result.sched_priority != 17) return 1;
    posix_spawnattr_setflags(&a, POSIX_SPAWN_SETSCHEDULER|POSIX_SPAWN_SETSCHEDPARAM);
    rc = posix_spawn(&child, "/usr/bin/true", NULL, &a, args, env);
    posix_spawnattr_destroy(&a);
    if (!rc) wait_ok(child);
    return rc != ENOTSUP || child != -123;
}
int main(int argc, char **argv) {
    unsigned i; int failures = 0;
    const struct {const char *name; int (*fn)(void);} cases[] = {
        {"spawn dup2/close/env", spawned_fd}, {"spawn owned open path", spawned_open},
        {"spawn attributes", spawned_attributes}, {"spawn exec failure", spawn_failure},
        {"spawn invalid action fd", spawn_badfd}, {"spawn cwd actions", spawn_cwd},
        {"spawn caller PATH", spawn_search}, {"reject unsupported cond clock", cond_clock},
        {"reject unsupported robust mutex", robust_attribute}, {"nextafterf float ULP", next_float},
        {"nexttoward long-double direction", toward_precision},
        {"open_memstream seek beyond end", memstream_gap}, {"fmemopen r+ update", memstream_update},
        {"fmemopen owned buffer", memstream_owned}, {"fmemopen full buffer NUL", memstream_full},
        {"fflush all publishes memory stream", memstream_global_flush}, {"fixed stream overflow errors", memstream_overflow},
        {"spawn same-fd CLOEXEC action", spawn_same_fd}, {"spawn internal fd isolation", spawn_private_fd},
        {"reject ignored stack address", stack_attribute}, {"reject ignored shared spin", shared_spin},
        {"spawn inherits caller signal mask", spawn_inherited_mask},
        {"update stream reads preserve caller buffer", update_read_preserved},
        {"scheduling attributes round-trip/reject", scheduling_attributes}
    };
    if (!realpath(argv[0], self_path)) return 2;
    self = self_path;
    snprintf(library_env, sizeof library_env, "LD_LIBRARY_PATH=%s",
             getenv("LD_LIBRARY_PATH") ? getenv("LD_LIBRARY_PATH") : "/opt/sst/lib");
    if (argc == 2) {
        if (!strcmp(argv[1], "--fd")) return !getenv("AUDIT_CHILD") || write(20, "ok", 2) != 2;
        if (!strcmp(argv[1], "--attributes")) {
            sigset_t m; struct sigaction a;
            get_mask(&m); sigaction(SIGUSR2, NULL, &a);
            if (sigismember(&m, SIGUSR1) != 1 || a.sa_handler != (__typeof__(a.sa_handler))SIG_DFL || getpgrp() != getpid()) {
                fprintf(stderr, "attributes mask=%d default=%d pgid=%ld pid=%ld\n", sigismember(&m, SIGUSR1), a.sa_handler == (__typeof__(a.sa_handler))SIG_DFL, (long)getpgrp(), (long)getpid());
                return 1;
            }
            return 0;
        }
        if (!strcmp(argv[1], "--inherited")) { sigset_t m; get_mask(&m); return sigismember(&m, SIGUSR1) != 1; }
        if (!strcmp(argv[1], "--cwd")) { char b[256]; return !getcwd(b, sizeof b) || strcmp(b, "/tmp"); }
    }
    for (i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        int rc = cases[i].fn(); printf("%s %s\n", rc ? "FAIL" : "PASS", cases[i].name); failures += rc != 0;
    }
    return failures != 0;
}
