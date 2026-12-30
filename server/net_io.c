#include "net_io.h"

#include <errno.h>
#include <sys/socket.h>
#include <sys/time.h>

int read_field(int fd, char *buf, size_t capacity) {
    size_t used = 0;

    while (used < capacity) {
        ssize_t got = recv(fd, &buf[used], 1, 0);
        if (got < 0 && errno == EINTR) {
            continue;
        }
        if (got <= 0) {
            return -1;
        }
        if (buf[used] == '\0') {
            return (int)used;
        }
        used++;
    }
    return -1;
}

int write_all(int fd, const void *data, size_t length) {
    const char *next = data;

    while (length > 0) {
        /* MSG_NOSIGNAL: si el otro extremo cuelga, SIGPIPE no debe parar el servidor. */
        ssize_t sent = send(fd, next, length, MSG_NOSIGNAL);
        if (sent < 0 && errno == EINTR) {
            continue;
        }
        if (sent <= 0) {
            return -1;
        }
        next += sent;
        length -= (size_t)sent;
    }
    return 0;
}

int set_timeouts(int fd, int seconds) {
    struct timeval limit = {.tv_sec = seconds, .tv_usec = 0};

    if (setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &limit, sizeof(limit)) == -1) {
        return -1;
    }
    return setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &limit, sizeof(limit));
}
