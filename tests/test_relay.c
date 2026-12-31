#include <assert.h>
#include <fcntl.h>
#include <poll.h>
#include <unistd.h>

static int player_fd = -1;
static size_t queued;

/* resume the player only once the relay is waiting for room */
static int relay_poll(struct pollfd *fds, nfds_t count, int timeout)
{
    if (count == 1 && fds[0].events == POLLOUT) {
        char bytes[4096];
        assert(timeout == -1);
        assert(queued > 0);
        while (queued) {
            ssize_t n = read(player_fd, bytes, sizeof bytes);
            assert(n > 0 && (size_t)n <= queued);
            queued -= (size_t)n;
        }
    }
    return poll(fds, count, timeout);
}

#define poll relay_poll
#define main relay_main
#include "../safari/relay/relay.c"
#undef main
#undef poll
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

    int flags = fcntl(target[0], F_GETFL);
    assert(flags >= 0);
    assert(fcntl(target[0], F_SETFL, flags | O_NONBLOCK) == 0);
    player_fd = target[1];
    ssize_t n;
    while ((n = write(target[0], bytes, sizeof bytes)) > 0)
        queued += (size_t)n;
    while ((n = write(target[0], bytes, 1)) > 0)
        queued++;
    assert(n < 0);
    assert(errno == EAGAIN || errno == EWOULDBLOCK);
    assert(write(source[0], "x", 1) == 1);
    assert(pass(source[1], target[0]) == active);
    assert(queued == 0);
    assert(read(target[1], bytes, 1) == 1 && bytes[0] == 'x');
    close(target[1]);
    assert(write(source[0], "y", 1) == 1);
    assert(pass(source[1], target[0]) < 0);
    close(source[0]);
    assert(pass(source[1], target[0]) == 0);
    close(source[1]);
    close(target[0]);
    return 0;
}
