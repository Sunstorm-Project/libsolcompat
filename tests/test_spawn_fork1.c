/* Exercise the Solaris threads linkage, where fork() can clone every thread. */
#include <thread.h>
#include <poll.h>
#include <spawn.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
extern char **environ;

struct rendezvous {
    pid_t parent;
    char fifo[128];
    int ready, witness;
};

static void *observer(void *arg)
{
    struct rendezvous *r = arg;
    int fd, i;
    if (write(r->ready, "r", 1) != 1)
        return (void *)1;
    /* The child is blocked opening the FIFO until the original observer
     * finishes this bounded observation interval. */
    for (i = 0; i < 100; ++i) {
        if (getpid() != r->parent) {
            (void)write(r->witness, "c", 1);
            return NULL;
        }
        /* Solaris usleep uses SIGALRM, which the watchdog also needs. */
        while (poll(NULL, 0, 10) < 0)
            if (errno != EINTR) return (void *)1;
    }
    fd = open(r->fifo, O_WRONLY);
    if (fd < 0)
        return (void *)1;
    close(fd);
    return NULL;
}

int main(void)
{
    char dir[] = "/tmp/solcompat-spawn-XXXXXX", c;
    char *args[] = {"/usr/bin/true", NULL};
    int ready[2], witness[2], status, rc;
    thread_t thread;
    void *result;
    pid_t child;
    struct rendezvous r;
    posix_spawn_file_actions_t actions;
    alarm(15);
    if (!mkdtemp(dir) || pipe(ready) || pipe(witness))
        return 1;
    snprintf(r.fifo, sizeof(r.fifo), "%s/fifo", dir);
    if (mkfifo(r.fifo, 0600))
        return 1;
    r.parent = getpid();
    r.ready = ready[1];
    r.witness = witness[1];
    if (posix_spawn_file_actions_init(&actions) ||
        posix_spawn_file_actions_addopen(&actions, 0, r.fifo, O_RDONLY, 0) ||
        thr_create(NULL, 0, observer, &r, THR_BOUND, &thread) ||
        read(ready[0], &c, 1) != 1)
        return 1;
    rc = posix_spawn(&child, args[0], &actions, NULL, args, environ);
    posix_spawn_file_actions_destroy(&actions);
    if (rc || waitpid(child, &status, 0) != child ||
        !WIFEXITED(status) || WEXITSTATUS(status) ||
        thr_join(thread, NULL, &result) || result)
        return 1;
    close(witness[1]);
    rc = read(witness[0], &c, 1);
    unlink(r.fifo);
    rmdir(dir);
    if (rc != 0) {
        puts("Unrelated thread ran in the spawn child");
        return 2;
    }
    puts("Only the spawning thread ran in the child");
    return 0;
}
