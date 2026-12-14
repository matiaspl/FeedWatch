#pragma once

// Android's fortified headers can inline recv as recvfrom, so intercept
// the call at the source boundary, before the compiler changes it.
#include <errno.h>
#include <sys/socket.h>
#include <sys/time.h>

static inline int feedwatch_connect(int fd, const struct sockaddr *address, socklen_t length) {
    const struct timeval timeout = {2, 0};
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout));
    int result = connect(fd, address, length);
    if (result < 0 && errno == EINPROGRESS) errno = ETIMEDOUT;
    return result;
}

static inline ssize_t feedwatch_recv(int fd, void *data, size_t length, int flags) {
    ssize_t count;
    do {
        count = recv(fd, data, length, flags);
    } while (count < 0 && errno == EINTR);
    // The pinned receiver's read loop expects negative errors even on EOF.
    if (count == 0 && length) {
        errno = ECONNRESET;
        return -1;
    }
    return count;
}

#define connect feedwatch_connect
#define recv feedwatch_recv
