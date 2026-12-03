/* Installed <spawn.h> must give the extensions C linkage too. */
#include <spawn.h>
int main() {
    posix_spawn_file_actions_t actions;
    int rc = posix_spawn_file_actions_init(&actions);
    if (!rc) rc = posix_spawn_file_actions_addchdir(&actions, "/tmp");
    posix_spawn_file_actions_destroy(&actions);
    return rc != 0;
}
