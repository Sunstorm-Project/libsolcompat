#include <spawn.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#include <pwd.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
extern char **environ;

/* Use a native executable so the secure loader need not accept the private
 * candidate library path in an executable with mismatched credentials. */
static int check_id(posix_spawnattr_t *attr, char *option, unsigned long expected)
{
    char *args[] = {"/usr/xpg4/bin/id", option, NULL};
    posix_spawn_file_actions_t actions;
    int fds[2], status, rc;
    pid_t child;
    char output[32], *end;
    ssize_t n;
    if (pipe(fds) || posix_spawn_file_actions_init(&actions) ||
        posix_spawn_file_actions_adddup2(&actions, fds[1], STDOUT_FILENO) ||
        posix_spawn_file_actions_addclose(&actions, fds[0]) ||
        posix_spawn_file_actions_addclose(&actions, fds[1]))
        return 1;
    rc = posix_spawn(&child, args[0], &actions, attr, args, environ);
    posix_spawn_file_actions_destroy(&actions);
    close(fds[1]);
    n = read(fds[0], output, sizeof(output) - 1);
    close(fds[0]);
    if (rc || waitpid(child, &status, 0) != child || !WIFEXITED(status) ||
        WEXITSTATUS(status) || n <= 0)
        return 1;
    output[n] = 0;
    return strtoul(output, &end, 10) != expected || end == output ||
           end[0] != '\n' || end[1] != 0;
}

int main(void)
{
    posix_spawnattr_t attr;
    struct passwd *user;
    gid_t effective_group = getegid();
    char *args[] = {"/usr/bin/true", NULL};
    pid_t pid = -1;
    if (posix_spawnattr_init(&attr) ||
        posix_spawnattr_setpgroup(&attr, -1) ||
        posix_spawnattr_setflags(&attr, POSIX_SPAWN_SETPGROUP))
        return 1;
    errno = EDOM;
    if (posix_spawn(&pid, args[0], NULL, &attr, args, environ) != EINVAL ||
        errno != EDOM || pid != -1)
        return 2;
    if (geteuid() != 0) {
        puts("SKIP distinct real/effective ID test requires root");
        return 0;
    }
    /* Only this test process and its short-lived children change IDs. */
    user = getpwnam("nobody");
    if (!user || !user->pw_uid || user->pw_gid == effective_group ||
        setregid(user->pw_gid, effective_group) || setreuid(user->pw_uid, 0))
        return 3;
    if (posix_spawnattr_setflags(&attr, 0) ||
        check_id(&attr, "-u", geteuid()) || check_id(&attr, "-g", getegid()))
        return 4;
    if (posix_spawnattr_setflags(&attr, POSIX_SPAWN_RESETIDS) ||
        check_id(&attr, "-u", getuid()) || check_id(&attr, "-g", getgid()))
        return 5;
    if (geteuid() != 0 || getegid() != effective_group)
        return 6;
    puts("Spawn preserved parent credentials, reset child IDs and reported invalid group");
    return posix_spawnattr_destroy(&attr) != 0;
}
