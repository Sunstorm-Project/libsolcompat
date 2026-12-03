/* Concurrent spawn must preserve each caller's mask and ordered actions. */
#include <pthread.h>
#include <spawn.h>
#include <signal.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/wait.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
static char executable[4096];
extern char **environ;
static void *worker(void *arg) {
    long blocked = (long)arg;
    sigset_t mask;
    unsigned i;
    sigemptyset(&mask); if (blocked) sigaddset(&mask, SIGUSR1);
    if (pthread_sigmask(SIG_SETMASK, &mask, NULL)) return (void *)1;
    for (i = 0; i < 8; ++i) {
        pid_t child; int rc, status;
        char *args[] = {executable, "--child", blocked ? "1" : "0", NULL};
        posix_spawn_file_actions_t actions;
        posix_spawn_file_actions_init(&actions);
        rc = posix_spawn_file_actions_addopen(&actions, 20, "/dev/null", O_RDONLY, 0);
        if (!rc) rc = posix_spawn_file_actions_adddup2(&actions, 20, 21);
        if (!rc) rc = posix_spawn_file_actions_addclose(&actions, 20);
        if (!rc) rc = posix_spawn(&child, executable, &actions, NULL, args, environ);
        posix_spawn_file_actions_destroy(&actions);
        if (rc || waitpid(child, &status, 0) != child || !WIFEXITED(status) || WEXITSTATUS(status))
            return (void *)1;
    }
    return NULL;
}
int main(int argc, char **argv) {
    pthread_t threads[4]; unsigned i; int failed = 0;
    if (argc == 3 && !strcmp(argv[1], "--child")) {
        sigset_t mask;
        if (pthread_sigmask(SIG_SETMASK, NULL, &mask)) return 1;
        return sigismember(&mask, SIGUSR1) != atoi(argv[2]) ||
               fcntl(20, F_GETFD) != -1 || fcntl(21, F_GETFD) < 0;
    }
    if (!realpath(argv[0], executable)) return 2;
    alarm(45); /* Bound this isolated regression if a fork/lock bug recurs. */
    for (i = 0; i < 4; ++i) if (pthread_create(&threads[i], NULL, worker, (void *)(long)(i & 1))) return 2;
    for (i = 0; i < 4; ++i) { void *result; if (pthread_join(threads[i], &result) || result) failed = 1; }
    alarm(0);
    puts(failed ? "FAIL concurrent spawn" : "PASS 32 concurrent spawns with per-thread masks/actions");
    return failed;
}
