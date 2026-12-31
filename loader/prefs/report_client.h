#ifndef W6_REPORT_CLIENT_H
#define W6_REPORT_CLIENT_H

#include <errno.h>
#include <spawn.h>
#include <stdio.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

/* the note stays in an unlinked file, the helper reads it on stdin */
static int w6_report_run(const char *path, int note, char *answer, size_t capacity)
{
    int ends[2], status;
    pid_t child;
    posix_spawn_file_actions_t actions;
    char *args[] = { (char *)path, "report", "-", NULL };
    char *environment[] = { NULL };
    if (!answer || capacity < 2)
        return -1;
    answer[0] = 0;
    if (note <= STDERR_FILENO || lseek(note, 0, SEEK_SET) < 0 || pipe(ends))
        return -1;
    if (ends[0] <= STDERR_FILENO || posix_spawn_file_actions_init(&actions))
        goto fail;
    int error = posix_spawn_file_actions_adddup2(&actions, note, STDIN_FILENO);
    if (!error)
        error = posix_spawn_file_actions_adddup2(&actions, ends[1], STDOUT_FILENO);
    if (!error)
        error = posix_spawn_file_actions_addclose(&actions, note);
    if (!error)
        error = posix_spawn_file_actions_addclose(&actions, ends[0]);
    if (!error)
        error = posix_spawn_file_actions_addclose(&actions, ends[1]);
    if (!error)
        error = posix_spawn(&child, path, &actions, NULL, args, environment);
    posix_spawn_file_actions_destroy(&actions);
    if (error)
        goto fail;
    close(ends[1]);

    size_t used = 0;
    while (used < capacity) {
        ssize_t n = read(ends[0], answer + used, capacity - used);
        if (n < 0 && errno == EINTR)
            continue;
        if (n < 0)
            error = errno;
        if (n <= 0)
            break;
        used += (size_t)n;
    }
    close(ends[0]);
    while (waitpid(child, &status, 0) < 0) {
        if (errno != EINTR) {
            error = errno;
            break;
        }
    }
    if (error || !used || used == capacity || !WIFEXITED(status) || answer[used - 1] != '\n' ||
        memchr(answer, 0, used) || memchr(answer, '\n', used - 1)) {
        answer[0] = 0;
        return -1;
    }
    answer[used - 1] = 0;
    return WEXITSTATUS(status);

fail:
    close(ends[0]);
    close(ends[1]);
    return -1;
}

#endif
