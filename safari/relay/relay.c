// safari's sandbox lets no one listen on a port, and the system player only takes http. launchd listens on the port and starts
// this for every connection, it carries the bytes to the file safari listens on and back. nothing runs while no video does
#include <errno.h>
#include <poll.h>
#include <signal.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#define SOCKET "/private/var/lib/webkit6/data/stream"

#ifndef W6_WRITE_TIMEOUT_MS
#define W6_WRITE_TIMEOUT_MS 10000
#endif

enum { failed = -1, finished = 0, active = 1 };

static int pass(int from, int to) {
    char bytes[32768];
    ssize_t n = recv(from, bytes, sizeof bytes, MSG_DONTWAIT);
    if (n < 0)
        return errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK ? active : failed;
    if (!n)
        return finished;

    for (ssize_t at = 0; at < n;) {
        ssize_t sent = send(to, bytes + at, (size_t)(n - at), MSG_DONTWAIT);
        if (sent < 0 && errno == EINTR)
            continue;
        if (sent < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            struct pollfd room = { to, POLLOUT, 0 };
            int ready;
            do {
                ready = poll(&room, 1, W6_WRITE_TIMEOUT_MS);
            } while (ready < 0 && errno == EINTR);
            if (ready <= 0 || !(room.revents & POLLOUT))
                return failed;
            continue;
        }
        if (sent <= 0)
            return failed;
        at += sent;
    }
    return active;
}

static int relay(int out) {
    struct pollfd ends[2] = { { 0, POLLIN, 0 }, { out, POLLIN, 0 } };
    for (;;) {
        int ready = poll(ends, 2, 120000);
        if (ready < 0 && errno == EINTR)
            continue;
        if (ready <= 0)
            return 1;
        if (ends[1].revents) {
            int result = pass(out, 0);
            if (result != active)
                return result == failed;
        }
        if (ends[0].revents) {
            int result = pass(0, out);
            if (result == failed)
                return 1;
            if (result == finished) {
                // the player can close its request and still read the response
                ends[0].fd = -1;
                if (shutdown(out, SHUT_WR) != 0)
                    return 1;
            }
        }
    }
}

int main(void) {
    struct sockaddr_un file = { 0 };
    int out = socket(AF_UNIX, SOCK_STREAM, 0);
    int status = 1;
    if (out < 0)
        return 1;
    signal(SIGPIPE, SIG_IGN);
    file.sun_family = AF_UNIX;
    strncpy(file.sun_path, SOCKET, sizeof file.sun_path - 1);
    if (connect(out, (struct sockaddr *)&file, sizeof file) == 0)
        status = relay(out);
    close(out);
    return status;
}
