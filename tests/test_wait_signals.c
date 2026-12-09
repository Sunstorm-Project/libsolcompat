#include <solcompat/poll_ext.h>
#include <errno.h>
#include <signal.h>
#include <string.h>
#include <stdio.h>
#include <unistd.h>

static volatile sig_atomic_t caught, expired;
static void record(int sig)
{
    if (sig == SIGUSR1) caught = 1;
    if (sig == SIGALRM) expired = 1;
}

static int check(int select_wait)
{
    sigset_t block, original, temporary, after;
    sigemptyset(&block);
    sigaddset(&block, SIGUSR1);
    if (sigprocmask(SIG_BLOCK, &block, &original)) return 1;
    temporary = original;
    sigdelset(&temporary, SIGUSR1);
    sigdelset(&temporary, SIGALRM);
    caught = expired = 0;
    if (raise(SIGUSR1)) return 1;
    alarm(2);
    int rc = select_wait ? pselect(0, NULL, NULL, NULL, NULL, &temporary) :
        ppoll(NULL, 0, NULL, &temporary);
    int error = errno;
    alarm(0);
    if (sigprocmask(SIG_SETMASK, &original, &after)) return 1;
    return rc != -1 || error != EINTR || !caught || expired ||
        !sigismember(&after, SIGUSR1);
}

static int descriptor_wait(void)
{
    int fd[2], bad = 1;
    if (pipe(fd)) return 1;
    unsigned char byte = 1;
    if (write(fd[1], &byte, 1) == 1) {
        struct pollfd event = {fd[0], POLLIN, 0};
        struct timespec limit = {1, 1000};
        sigset_t original, blocked, after;
        if (sigprocmask(SIG_SETMASK, NULL, &original)) goto done;
        blocked = original;
        sigaddset(&blocked, SIGUSR1);
        fd_set fds;
        FD_ZERO(&fds);
        FD_SET(fd[0], &fds);
        bad = ppoll(&event, 1, &limit, &blocked) != 1 || !(event.revents & POLLIN) ||
            pselect(fd[0]+1, &fds, NULL, NULL, &limit, &blocked) != 1 ||
            !FD_ISSET(fd[0], &fds) || sigprocmask(SIG_SETMASK, NULL, &after) ||
            sigismember(&original, SIGUSR1) != sigismember(&after, SIGUSR1);
    }
done:
    close(fd[0]);
    close(fd[1]);
    return bad;
}

int main(void)
{
    struct sigaction action = {0};
    action.sa_handler = record;
    sigemptyset(&action.sa_mask);
    if (sigaction(SIGUSR1, &action, NULL) || sigaction(SIGALRM, &action, NULL))
        return 1;
    int poll_failed = check(0), select_failed = check(1);
    printf("Pending signal waits: ppoll=%d pselect=%d\n", poll_failed, select_failed);
    return poll_failed || select_failed || descriptor_wait();
}
