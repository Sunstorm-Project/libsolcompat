#include <sys/types.h>
#include <sys/wait.h>
#include <sys/auxv.h>
#include <unistd.h>
#include <pwd.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern int issetugid(void);
extern char *secure_getenv(const char *);

static const char marker[] = "SOLCOMPAT_TEST_MARKER";

static int check_child(const char *kind)
{
    int flagged_at_start = getauxval(AT_SECURE) == 1 && issetugid() && !secure_getenv(marker);
    if (!strcmp(kind, "group")) {
        if (setgid(getgid())) return 2;
    } else if (setuid(getuid())) {
        return 3;
    }
    if (getgid() != getegid() || getuid() != geteuid()) return 4;
    if (!issetugid() || secure_getenv(marker)) {
        puts("Lost credential protection after equalizing IDs");
        return 5;
    }
    return !flagged_at_start || getauxval(AT_SECURE) != 1;
}

static int check_exec(const char *program, const char *kind, const struct passwd *user)
{
    pid_t pid = fork();
    int status;
    if (pid == 0) {
        if (!strcmp(kind, "group")) {
            if (setregid(user->pw_gid, getegid())) _exit(5);
        } else if (setreuid(user->pw_uid, geteuid())) {
            _exit(6);
        }
        execl(program, program, kind, (char *)0);
        _exit(7);
    }
    return pid < 0 || waitpid(pid, &status, 0) != pid || !WIFEXITED(status) ||
           WEXITSTATUS(status) != 0;
}

int main(int argc, char **argv)
{
    struct passwd *user;
    int failed = 0;
    if (argc == 2) return check_child(argv[1]);
    if (setenv(marker, "1", 1) || getauxval(AT_SECURE) || issetugid() ||
        !secure_getenv(marker) || strcmp(secure_getenv(marker), "1"))
        return 1;
    errno = 0;
    if (getauxval(AT_SUN_UID) != (unsigned long)geteuid() || errno ||
        getauxval(AT_SUN_RGID) != (unsigned long)getgid() || errno)
        failed = 1;
    if (geteuid() != 0) {
        puts("SKIP child credential transitions require root");
        return failed;
    }
    user = getpwnam("nobody");
    if (!user || user->pw_uid == geteuid() || user->pw_gid == getegid()) return 3;
    failed |= check_exec(argv[0], "user", user);
    failed |= check_exec(argv[0], "group", user);
    if (failed) return 4;
    puts("Checked ordinary startup and retained exec-time UID and GID protection");
    return 0;
}
