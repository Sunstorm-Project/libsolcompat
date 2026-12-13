/* Real Solaris sockets/signals; only provider selection/connect are injected. */
#include <stdint.h>
#include <stdio.h>
#include <sys/wait.h>
#include <sys/syscall.h>
#include <signal.h>
#include <pthread.h>
/* Load the installed socket redirect before substituting the test provider. */
#include <sys/socket.h>
int peer_connect(int, const struct sockaddr *, socklen_t);
#undef socket
int peer_socket(int, int, int);
#define open peer_open
#define socket peer_socket
#define connect peer_connect
#include "../src/random.c"
#undef open
#undef socket
#undef connect
static int endpoint;
static volatile sig_atomic_t pipe_signals;
int peer_open(const char *p, int flags, ...) { (void)p; (void)flags; errno = ENOENT; return -1; }
int peer_socket(int a, int b, int c) { (void)a; (void)b; (void)c; return dup(endpoint); }
int peer_connect(int fd, const struct sockaddr *a, socklen_t n) { (void)fd; (void)a; (void)n; return 0; }
static void pipe_handler(int signal) { (void)signal; ++pipe_signals; }
static int scenario(int which) {
    int pair[2], rc, error; unsigned char b[32]; sigset_t set, pending, current;
    struct sigaction action;
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, pair)) return 1;
    endpoint = pair[0]; close(pair[1]);
    sigemptyset(&set); sigaddset(&set, SIGPIPE);
    memset(&action, 0, sizeof action); sigemptyset(&action.sa_mask);
    action.sa_handler = (__typeof__(action.sa_handler))SIG_DFL;
    if (sigaction(SIGPIPE, &action, NULL)) return 1;
    pthread_sigmask(SIG_UNBLOCK, &set, NULL);
    syscall(SYS_sigprocmask, SIG_UNBLOCK, &set, NULL);
    if (which == 1 || which == 2) {
        pthread_sigmask(SIG_BLOCK, &set, NULL);
        syscall(SYS_sigprocmask, SIG_BLOCK, &set, NULL);
        if (which == 1) kill(getpid(), SIGPIPE);
    }
    if (which == 3) {
        memset(&action, 0, sizeof action); sigemptyset(&action.sa_mask);
        action.sa_handler = (__typeof__(action.sa_handler))pipe_handler;
        if (sigaction(SIGPIPE, &action, NULL)) return 1;
    }
    errno = 0; rc = getentropy(b, sizeof b); error = errno; close(endpoint);
    if (rc != -1 || error != EIO || pipe_signals) { fprintf(stderr,"rc=%d errno=%d signals=%d\n",rc,error,(int)pipe_signals); return 1; }
    if (sigpending(&pending)) return 1;
    if (sigismember(&pending, SIGPIPE) != (which == 1)) { fprintf(stderr,"pending=%d case=%d\n",sigismember(&pending,SIGPIPE),which); return 1; }
    syscall(SYS_sigprocmask, SIG_SETMASK, NULL, &current);
    if (sigismember(&current, SIGPIPE) != (which == 1 || which == 2)) { fprintf(stderr,"mask=%d case=%d\n",sigismember(&current,SIGPIPE),which); return 1; } return 0;
}
int main(void) {
    if (setenv("SOLCOMPAT_EGD_SOCKET", "/tmp/mock-entropy", 1)) return 1;
    int i, failed = 0;
    unsetenv("SOLCOMPAT_ALLOW_WEAK_RANDOM");
    for (i = 0; i < 4; ++i) {
        pid_t p = fork(); int status;
        if (!p) { alarm(5); _exit(scenario(i)); }
        if (p < 0 || waitpid(p, &status, 0) != p) return 2;
        if (!WIFEXITED(status) || WEXITSTATUS(status)) { printf("FAIL peer-disconnect scenario %d status=%d\n", i, status); ++failed; }
        else printf("PASS peer-disconnect scenario %d\n", i);
    }
    return failed != 0;
}
