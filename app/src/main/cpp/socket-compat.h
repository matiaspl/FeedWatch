#pragma once

// Android's fortified headers can inline recv as recvfrom, so intercept
// the call at the source boundary, before the compiler changes it.
#include <errno.h>
#include <android/log.h>
#include <android/multinetwork.h>
#include <stdint.h>
#include <sys/socket.h>
#include <sys/time.h>

// Each capture runs on its own thread. Keep network selection local to it.
static _Thread_local uint64_t feedwatch_network_handle;
void feedwatch_set_network(uint64_t handle) {
    feedwatch_network_handle = handle;
}

static inline int feedwatch_connect(int fd, const struct sockaddr *address, socklen_t length) {
    if (feedwatch_network_handle && android_setsocknetwork(feedwatch_network_handle, fd) != 0)
        __android_log_print(ANDROID_LOG_WARN, "FeedWatch", "Cannot bind NDI socket to LAN: %d", errno);
    // Allow full video frames to arrive in bursts on high-latency LAN links.
    const int receive_buffer = 4 * 1024 * 1024;
    setsockopt(fd, SOL_SOCKET, SO_RCVBUF, &receive_buffer, sizeof(receive_buffer));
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
