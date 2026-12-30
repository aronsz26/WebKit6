#define main relay_main
#include "../safari/relay/relay.c"
#undef main
#include <assert.h>
#include <sys/wait.h>

static void test_response_after_shutdown(void)
{
    int player[2], stream[2], status;
    char bytes[3];
    assert(socketpair(AF_UNIX, SOCK_STREAM, 0, player) == 0);
    assert(socketpair(AF_UNIX, SOCK_STREAM, 0, stream) == 0);
    pid_t child = fork();
    assert(child >= 0);
    if (!child) {
        close(player[0]);
        close(stream[0]);
        assert(dup2(player[1], 0) == 0);
        close(player[1]);
        _exit(relay(stream[1]));
    }
    close(player[1]);
    close(stream[1]);
    assert(write(player[0], "get", 3) == 3);
    assert(shutdown(player[0], SHUT_WR) == 0);
    assert(recv(stream[0], bytes, 3, MSG_WAITALL) == 3);
    assert(!memcmp(bytes, "get", 3));
    assert(read(stream[0], bytes, 1) == 0);
    assert(write(stream[0], "mp4", 3) == 3);
    close(stream[0]);
    assert(recv(player[0], bytes, 3, MSG_WAITALL) == 3);
    assert(!memcmp(bytes, "mp4", 3));
    close(player[0]);
    assert(waitpid(child, &status, 0) == child);
    assert(WIFEXITED(status) && WEXITSTATUS(status) == 0);
}

int main(void)
{
    int source[2], target[2];
    char bytes[4096] = { 0 };
    signal(SIGPIPE, SIG_IGN);
    alarm(3);
    test_response_after_shutdown();
    assert(socketpair(AF_UNIX, SOCK_STREAM, 0, source) == 0);
    assert(socketpair(AF_UNIX, SOCK_STREAM, 0, target) == 0);
    assert(write(source[0], "abc", 3) == 3);
    assert(pass(source[1], target[0]) > 0);
    assert(read(target[1], bytes, sizeof bytes) == 3);
    assert(!memcmp(bytes, "abc", 3));

    while (send(target[0], bytes, sizeof bytes, MSG_DONTWAIT) > 0)
        continue;
    assert(errno == EAGAIN || errno == EWOULDBLOCK);
    assert(write(source[0], "x", 1) == 1);
    assert(pass(source[1], target[0]) < 0);
    close(target[1]);
    assert(write(source[0], "y", 1) == 1);
    assert(pass(source[1], target[0]) < 0);
    close(source[0]);
    assert(pass(source[1], target[0]) == 0);
    close(source[1]);
    close(target[0]);
    return 0;
}
