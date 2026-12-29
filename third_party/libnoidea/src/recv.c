// SPDX-License-Identifier: LGPL-2.1-or-later
/*****************************************************************************
 * recv.c: NDI receiver implementation
 *****************************************************************************
 * Copyright © 2025 libnoidea authors and VideoLAN
 *
 * Authors: Tobias Ebsen <tobiasebsen@gmail.com>
 *          Ahmed Hamed <ahmedhamed3699@gmail.com>
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms of the GNU Lesser General Public License as published by
 * the Free Software Foundation; either version 2.1 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public License
 * along with this program; if not, write to the Free Software Foundation,
 * Inc., 51 Franklin Street, Fifth Floor, Boston MA 02110-1301, USA.
 *****************************************************************************/

#include <noidea/recv.h>
#include <scramble.h>
#include "buffer.h"

#define _POSIX_C_SOURCE 200809L
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <errno.h>

#ifdef _WIN32
#include <ws2tcpip.h>
#include <winsock2.h>
#else
#include <fcntl.h>
#include <sys/socket.h>
#include <sys/ioctl.h>
#include <netinet/in.h>
#include <netdb.h>
#include <unistd.h>
#endif

#if defined _WIN32
#if defined _WIN64
#define PLATFORM_NAME "WIN64"
#else
#define PLATFORM_NAME "WIN32"
#endif
#elif defined __linux__
#if defined __ANDROID__
#define PLATFORM_NAME "ANDROID"
#else
#define PLATFORM_NAME "LINUX"
#endif
#elif defined __APPLE__
#define PLATFORM_NAME "APPLE"
#elif defined __wasm__
#define PLATFORM_NAME "WASM"
#else
#define PLATFORM_NAME "UNKNOWN"
#endif

#ifdef HAVE_POLL
#include <poll.h>
#else
#include <compat/poll.h>
#endif

#define MAX_INT16_F 32767.0f
#define EXTRA_BUFFER_SIZE 1024
#define PACKET_HEADER_SIZE 12
#define META_COUNT 5

typedef struct {
    int socket_fd;
    int is_nonblocking;

    uint8_t *buffer;
    size_t size;
    size_t received_size;
    size_t offset;

    int current_meta_index;
    size_t sent_size;

    struct addrinfo *addr_list;
    struct addrinfo *curr_addr;

    int metadata_is_sent;
    noidea_packet_metadata_t meta[META_COUNT];

    noidea_data_cb callback;
    void *user_data;
} internal_recv_ctx_t;

#ifdef _WIN32
static int system_InitWSA(int hi, int lo) {
    WSADATA data;

    if (WSAStartup(MAKEWORD(hi, lo), &data) != 0)
        return -1;

    if (LOBYTE(data.wVersion) == hi && HIBYTE(data.wVersion) == lo)
        return 0;

    WSACleanup();
    return -1;
}

static void system_Init(void) {
    if (system_InitWSA(2, 2) && system_InitWSA(1, 1)) {
        fputs("Error: cannot initialize Winsocks\n", stderr);
    }
}
#else
static void system_Init(void) {}
#endif

static int fill_from_internal_buffer(internal_recv_ctx_t *ictx, uint8_t *buf, size_t len) {
    int available = 0;

    if (!ictx->is_nonblocking)
        return 0;

    int remaining = ictx->received_size - ictx->offset;
    if (remaining > 0) {
        available = remaining < (int)len ? remaining : (int)len;
        memcpy(buf, ictx->buffer + ictx->offset, available);
        ictx->offset += available;
        len -= available;
    }

    if (len > 0 && ictx->offset + len > ictx->size) {
        size_t new_size = ictx->size + len + EXTRA_BUFFER_SIZE;
        uint8_t *new_buffer = realloc(ictx->buffer, new_size);
        if (!new_buffer) {
            fprintf(stderr, "Failed to reallocate memory for read/write buffer\n");
            return -1;
        }
        ictx->buffer = new_buffer;
        ictx->size = new_size;
    }

    return available;
}

static int socket_recv(internal_recv_ctx_t *ictx, uint8_t *buf, size_t len, int flags) {
    int available = fill_from_internal_buffer(ictx, buf, len);
    if (available < 0)
        return -1;

    buf += available;
    len -= available;
    if (len == 0) 
        return available;

    size_t rb = 0;
    while (rb < len) {
#ifdef _WIN32
        int n = recv(ictx->socket_fd, (char *)(buf + rb), len - rb, flags);
        int wsaerr = WSAGetLastError();
        if (wsaerr == WSAEWOULDBLOCK)
            errno = EAGAIN;
#else
        int n = recv(ictx->socket_fd, buf + rb, len - rb, flags);
#endif
        if (n < 0) {
            if (errno == EINTR) continue;
            return -1;
        }
        if (n == 0) {
            errno = ECONNRESET;
            return -1;
        }

        if (ictx->is_nonblocking) {
            memcpy(ictx->buffer + ictx->received_size, buf + rb, n);
            ictx->received_size += n;
            ictx->offset = ictx->received_size;
        }
        rb += n;
    }
    return rb;
}

static int socket_send(internal_recv_ctx_t *ictx, const uint8_t *buf, size_t len, int flags) {
    size_t sb = 0;

    len -= ictx->sent_size;
    buf += ictx->sent_size;
    while (sb < len) {
#ifdef _WIN32
        int n = send(ictx->socket_fd, (const char *)(buf + sb), len - sb, flags);
        int wsaerr = WSAGetLastError();
        if (wsaerr == WSAEWOULDBLOCK)
            errno = EAGAIN;
#else
        int n = send(ictx->socket_fd, buf + sb, len - sb, flags);
#endif
        if (n < 0) {
            if (errno == EINTR) continue;
            return -1;
        }
        if (n == 0) {
            errno = ECONNRESET;
            return -1;
        }
        sb += n;
        ictx->sent_size += n;
    }
    return sb;
}

static inline void socket_close(internal_recv_ctx_t *ictx) {
#ifdef _WIN32
    closesocket(ictx->socket_fd);
#else
    close(ictx->socket_fd);
#endif
    ictx->socket_fd = -1;
}

static inline int socket_nonblocking(int fd) {
#ifdef _WIN32
    u_long mode = 1;
    return ioctlsocket(fd, FIONBIO, &mode);
#else
    int flags = fcntl(fd, F_GETFL, 0);
    return fcntl(fd, F_SETFL, flags | O_NONBLOCK);
#endif
}

static inline void unscramble(int type, uint8_t *buf, int len, uint32_t seed) {
    if (!type)
        unscramble_type1(buf, len, seed);
    else
        unscramble_type2(buf, len, seed);
}

static int send_metadata(internal_recv_ctx_t *ictx, noidea_packet_metadata_t *meta) {
    const size_t payload_len = meta->size + 1;
    const size_t len = payload_len + 20;
    uint8_t *buffer = malloc(len);

    if (!buffer) {
        fprintf(stderr, "Failed to allocate memory for metadata buffer\n");
        return -1;
    }

    SetWLE(buffer, 0, 0x8001);            /* Version/Scrambling type */
    SetWLE(buffer, 2, NDI_DATA_METADATA); /* Message Type */
    SetDWLE(buffer, 4, 8);                /* Header Length */
    SetDWLE(buffer, 8, payload_len);      /* Payload Length */
    SetQWLE(buffer, 12, 0);               /* Zeros */

    memcpy(buffer + 20, meta->data, meta->size);

    buffer[20 + meta->size] = 0;
    scramble_type1(buffer + 12, payload_len + 8, payload_len + 8);
    int ret = socket_send(ictx, buffer, len, 0);
    free(buffer);
    return ret < 0 ? -1 : 0;
}

static int socket_wait(noidea_recv_ctx_t ctx, int timeout_ms) {
    internal_recv_ctx_t *ictx = ctx;

    if (!ictx) {
        fprintf(stderr, "Invalid NDI receive context\n");
        return -1;
    }

    struct pollfd fd;
    fd.fd = ictx->socket_fd;
    fd.events = POLLIN;
    fd.revents = 0;

    if (poll(&fd, 1, timeout_ms) <= 0) {
        if (errno == EBADF) {
            fprintf(stderr, "Socket is closed\n");
            socket_close(ictx);
        }
        return -1;
    }

    return 0;
}

noidea_recv_ctx_t noidea_recv_create(noidea_opts *opts, noidea_data_cb callback, void *user_data, int is_nonblocking) {
    internal_recv_ctx_t *ictx = calloc(1, sizeof(*ictx));
    if (!ictx) {
        fprintf(stderr, "Failed to allocate memory for NDI receive context\n");
        return NULL;
    }

    char port_str[10];
    snprintf(port_str, sizeof(port_str), "%d", opts->port);

    int ret;
    struct addrinfo hints;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_protocol = IPPROTO_TCP;
    ictx->addr_list = NULL;
    ictx->curr_addr = NULL;
    if ((ret = getaddrinfo(opts->host, port_str, &hints, &ictx->addr_list)) != 0) {
        fprintf(stderr, "getaddrinfo: %s\n", gai_strerror(ret));
        free(ictx);
        return NULL;
    }

    system_Init();

    ictx->socket_fd = -1;
    ictx->callback = callback;
    ictx->user_data = user_data;
    ictx->curr_addr = ictx->addr_list;
    ictx->is_nonblocking = is_nonblocking;
    ictx->metadata_is_sent = 0;
    ictx->buffer = NULL;
    ictx->size = 0;
    ictx->received_size = 0;
    ictx->offset = 0;
    ictx->current_meta_index = 0;
    ictx->sent_size = 0;

    ictx->meta[0].size = snprintf(ictx->meta[0].data, META_MAX_LEN,
        "<ndi_version text=\"3\" video=\"7\" audio=\"5\" sdk=\"6.3.0.3\" platform=\"" PLATFORM_NAME "\"/>");
    ictx->meta[1].size = snprintf(ictx->meta[1].data, META_MAX_LEN,
        "<ndi_identify name=\"libnoidea\"/>");
    ictx->meta[2].size = snprintf(ictx->meta[2].data, META_MAX_LEN,
        "<ndi_video quality=\"high\" quality_timestamp=\"0\"/>");
    ictx->meta[3].size = snprintf(ictx->meta[3].data, META_MAX_LEN,
        "<ndi_enabled_streams video=\"true\" audio=\"true\" text=\"true\" shq_skip_block=\"true\" shq_short_dc=\"true\"/>");
    ictx->meta[4].size = snprintf(ictx->meta[4].data, META_MAX_LEN,
        "<ndi_tally on_program=\"%s\" on_preview=\"%s\"/>",
        (opts->initial_tally_state == NDI_TALLY_LIVE) ? "true" : "false",
        (opts->initial_tally_state == NDI_TALLY_PREVIEW) ? "true" : "false");

    return ictx;
}

/* Select the proxy before the initial handshake. */
int noidea_recv_set_low_bandwidth(noidea_recv_ctx_t ctx) {
    internal_recv_ctx_t *receiver = ctx;
    if (!receiver || receiver->metadata_is_sent || receiver->current_meta_index || receiver->sent_size)
        return -1;
    receiver->meta[2].size = snprintf(receiver->meta[2].data, META_MAX_LEN,
        "<ndi_video quality=\"low\" quality_timestamp=\"0\"/>");
    return 0;
}

int noidea_recv_send_metadata(noidea_recv_ctx_t ctx) {
    internal_recv_ctx_t *ictx = ctx;
    errno = 0;

    if (!ictx) {
        fprintf(stderr, "Invalid NDI receive context\n");
        return -1;
    }

    if (ictx->metadata_is_sent) {
        fprintf(stderr, "Metadata already sent\n");
        return -1;
    }

    if (ictx->socket_fd <= 0) {
        fprintf(stderr, "Socket is not connected\n");
        return -1;
    }

    for (int i = ictx->current_meta_index; i < META_COUNT; i++) {
        if (send_metadata(ctx, &ictx->meta[i]) < 0) {
            if (errno != EAGAIN) {
                fprintf(stderr, "Failed to send metadata message %d\n", i);
                ictx->current_meta_index = 0;
                ictx->sent_size = 0;
                return -1;
            }
            return -EAGAIN;
        }
        ictx->current_meta_index++;
        ictx->sent_size = 0;
    }
    ictx->metadata_is_sent = 1;
    ictx->current_meta_index = 0;
    ictx->sent_size = 0;

    return 0;
}

int noidea_recv_connect(noidea_recv_ctx_t ctx) {
    internal_recv_ctx_t *ictx = ctx;
    errno = 0;

    if (!ictx) {
        fprintf(stderr, "Invalid NDI receive context\n");
        return -1;
    }

    socket_close(ictx);
    for (struct addrinfo *p = ictx->curr_addr; p != NULL; p = p->ai_next) {
        ictx->socket_fd = socket(p->ai_family, p->ai_socktype, p->ai_protocol);
        if (ictx->socket_fd < 0)
            continue;

        if (connect(ictx->socket_fd, p->ai_addr, p->ai_addrlen) < 0) {
#ifdef _WIN32
            int wsaerr = WSAGetLastError();
            if (wsaerr == WSAEINPROGRESS)
                errno = EINPROGRESS;
#endif
            if (errno == EINPROGRESS) {
                ictx->curr_addr = p->ai_next;
                return -EINPROGRESS;
            }
            socket_close(ictx);
            continue;
        }

        if (ictx->is_nonblocking && socket_nonblocking(ictx->socket_fd) < 0) {
            socket_close(ictx);
            continue;
        }

        break;
    }
    freeaddrinfo(ictx->addr_list);
    ictx->addr_list = NULL;

    if (ictx->socket_fd <= 0) {
        fprintf(stderr, "Connection failed!\n");
        return -1;
    }

    return 0;
}

int noidea_recv_close(noidea_recv_ctx_t ctx) {
    internal_recv_ctx_t *ictx = ctx;

    if (!ictx) {
        fprintf(stderr, "Invalid NDI receive context\n");
        return -1;
    }

    if (ictx->socket_fd > 0)
        socket_close(ictx);

    if (ictx->addr_list)
        freeaddrinfo(ictx->addr_list);
    if (ictx->buffer)
        free(ictx->buffer);
    free(ictx);

    return 0;
}

int noidea_recv_is_connected(noidea_recv_ctx_t ctx) {
    internal_recv_ctx_t *ictx = ctx;
    if (!ictx) {
        fprintf(stderr, "Invalid NDI receive context\n");
        return -1;
    }
    return ictx->socket_fd > 0;
}

int noidea_recv_get_socket_fd(noidea_recv_ctx_t ctx) {
    internal_recv_ctx_t *ictx = ctx;
    if (!ictx) {
        fprintf(stderr, "Invalid NDI receive context\n");
        return -1;
    }
    return ictx->socket_fd;
}

int noidea_recv_which_events(noidea_recv_ctx_t ctx) {
    internal_recv_ctx_t *ictx = ctx;
    if (!ictx) {
        fprintf(stderr, "Invalid NDI receive context\n");
        return -1;
    }

    if (ictx->socket_fd <= 0)
        return POLLOUT;
    if (ictx->current_meta_index > 0 || ictx->sent_size > 0)
        return POLLOUT;

    return POLLIN;
}

static void free_video(noidea_packet_video_t *video) {
    if (!video)
        return;

    free(video->data);
    video->data = NULL;
    free(video);
}

static void free_audio(noidea_packet_audio_t *audio) {
    if (!audio)
        return;

    for (uint32_t i = 0; i < audio->num_channels && i < NDI_NUM_DATA_POINTERS; i++) {
        free(audio->data[i]);
        audio->data[i] = NULL;
    }
    free(audio);
}

static void free_metadata(noidea_packet_metadata_t *meta) {
    if (!meta)
        return;
    free(meta);
}

static int process_video_packet(internal_recv_ctx_t *ictx, uint32_t header_len,
                                uint32_t data_len, uint16_t version) {
    int ret = 0;
    noidea_packet_video_t *video = NULL;
    uint8_t *header = malloc(header_len);
    if (!header) {
        fprintf(stderr, "Failed to allocate memory for video header\n");
        return -1;
    }
    if (socket_recv(ictx, header, header_len, 0) < 0) {
        if (errno != EAGAIN)
            fprintf(stderr, "Failed to receive video header\n");
        ret = -1;
        goto cleanup_video_capture;
    }
    unscramble(version > 3, header, header_len, header_len + data_len);

    video = malloc(sizeof(*video));
    if (!video) {
        fprintf(stderr, "Failed to allocate memory for video packet\n");
        ret = -1;
        goto cleanup_video_capture;
    }

    /* Preview FourCCs can be lowercase on the wire. Keep the existing
     * packet ABI and report the canonical codec name to callers. */
    uint32_t wire_fourcc = GetDWLE(header, 0);
    video->fourcc = 0;
    for (unsigned i = 0; i < 4; i++) {
        uint8_t c = (wire_fourcc >> (8 * i)) & 0xff;
        if (c >= 'a' && c <= 'z') c -= 'a' - 'A';
        video->fourcc |= (uint32_t)c << (8 * i);
    }
    video->width = GetDWLE(header, 4);
    video->height = GetDWLE(header, 8);
    video->fps_num = GetDWLE(header, 12);
    video->fps_den = GetDWLE(header, 16);
    video->timecode = GetQWLE(header, 48);
    uint32_t field = GetDWLE(header, 24);
    video->field = field == 1 || field == 2 ? field : 0;
    video->size = data_len;
    video->data = malloc(data_len);
    if (!video->data) {
        fprintf(stderr, "Failed to allocate memory for video data\n");
        ret = -1;
        goto cleanup_video_capture;
    }
    if (socket_recv(ictx, video->data, data_len, 0) < 0) {
        if (errno != EAGAIN)
            fprintf(stderr, "Failed to receive video data\n");
        ret = -1;
        goto cleanup_video_capture;
    }

    noidea_packet_t video_packet = {NDI_DATA_VIDEO, video};
    if (ictx->callback(&video_packet, ictx->user_data) < 0) {
        fprintf(stderr, "Callback failed for video packet\n");
        ret = -1;
        goto cleanup_video_capture;
    }

cleanup_video_capture:
    free(header);
    free_video(video);
    return errno == EAGAIN ? -EAGAIN : ret;
}

static int process_audio_packet(internal_recv_ctx_t *ictx, uint32_t header_len,
                                uint32_t data_len, uint16_t version) {
    int ret = 0;
    noidea_packet_audio_t *audio = NULL;
    uint8_t *data = NULL, *data_ptr = NULL;
    uint8_t *header = malloc(header_len);
    if (!header) {
        fprintf(stderr, "Failed to allocate memory for audio header\n");
        return -1;
    }
    if (socket_recv(ictx, header, header_len, 0) < 0) {
        if (errno != EAGAIN)
            fprintf(stderr, "Failed to receive audio header\n");
        ret = -1;
        goto cleanup_audio_capture;
    }
    unscramble(version > 2, header, header_len, header_len + data_len);

    audio = calloc(1, sizeof(*audio));
    if (!audio) {
        fprintf(stderr, "Failed to allocate memory for audio packet\n");
        ret = -1;
        goto cleanup_audio_capture;
    }

    audio->fourcc = GetDWLE(header, 0);
    audio->num_samples = GetDWLE(header, 4);
    audio->num_channels = GetDWLE(header, 8);
    audio->sample_rate = GetDWLE(header, 12);
    audio->timecode = GetQWLE(header, 16);

    float scale_factors[16];
    uint32_t num_nonzero_channels = 0;
    int16_t bps = sizeof(int16_t);
    size_t scale_factors_size = 0;

    data_ptr = data = malloc(data_len);
    if (!data) {
        fprintf(stderr, "Failed to allocate memory for audio data\n");
        ret = -1;
        goto cleanup_audio_capture;
    }
    if (socket_recv(ictx, data, data_len, 0) < 0) {
        if (errno != EAGAIN)
            fprintf(stderr, "Failed to receive audio data\n");
        ret = -1;
        goto cleanup_audio_capture;
    }

    /* Not before the body is read, or it would pass for the next packet. */
    if (audio->num_channels == 0 || audio->num_channels > NDI_NUM_DATA_POINTERS ||
        audio->num_samples == 0 || audio->num_samples > 65536) {
        fprintf(stderr, "Unsupported number of audio channels or samples\n");
        ret = -1;
        goto cleanup_audio_capture;
    }

    if (audio->fourcc == NDI_FOURCC_FOWT) {
        bps = sizeof(float);
        scale_factors_size = audio->num_channels * sizeof(float);
        if (data_len < scale_factors_size) {
            ret = -1;
            goto cleanup_audio_capture;
        }
        for (uint32_t i = 0; i < audio->num_channels; i++) {
            uint32_t tmp = GetDWLE(data, 0);
            memcpy(&scale_factors[i], &tmp, sizeof(float));
            if (scale_factors[i] != 0.0f)
                num_nonzero_channels++;
            data += sizeof(float);
        }
    } else if (audio->fourcc == NDI_FOURCC_SOWT) {
        for (uint32_t i = 0; i < audio->num_channels; i++) {
            scale_factors[i] = 1.0f;
        }
        num_nonzero_channels = audio->num_channels;
    }

    uint64_t required_data_len = (uint64_t)num_nonzero_channels * audio->num_samples * sizeof(int16_t);
    if (data_len < scale_factors_size || data_len - scale_factors_size < required_data_len) {
        fprintf(stderr, "Received audio data length is less than required\n");
        ret = -1;
        goto cleanup_audio_capture;
    }

    if (audio->fourcc != NDI_FOURCC_FOWT && audio->fourcc != NDI_FOURCC_SOWT) {
        ret = -1;
        goto cleanup_audio_capture;
    }

    for (uint32_t i = 0; i < audio->num_channels; i++) {
        audio->data[i] = malloc(audio->num_samples * bps);
        if (!audio->data[i]) {
            fprintf(stderr, "Failed to allocate memory for audio channel %u\n", i);
            ret = -1;
            goto cleanup_audio_capture;
        }
    }

    for (uint32_t j = 0; j < audio->num_samples; j++) {
        for (uint32_t i = 0; i < audio->num_channels; i++) {
            if (scale_factors[i] == 0.0f)
                memset(&audio->data[i][bps * j], 0, bps);
            else {
                int16_t sample = GetWLE(data, 0);
                if (bps == sizeof(int16_t)) {
                    memcpy(&audio->data[i][bps * j], &sample, bps);
                } else if (bps == sizeof(float)) {
                    float f_sample = (scale_factors[i] / MAX_INT16_F) * sample;
                    memcpy(&audio->data[i][bps * j], &f_sample, bps);
                }
                data += sizeof(int16_t);
            }
        }
    }

    noidea_packet_t audio_packet = {NDI_DATA_AUDIO, audio};
    if (ictx->callback(&audio_packet, ictx->user_data) < 0) {
        fprintf(stderr, "Callback failed for audio packet\n");
        ret = -1;
        goto cleanup_audio_capture;
    }

cleanup_audio_capture:
    free(header);
    free(data_ptr);
    free_audio(audio);
    return errno == EAGAIN ? -EAGAIN : ret;
}

static int process_metadata_packet(internal_recv_ctx_t *ictx, uint32_t header_len,
                                   uint32_t data_len, uint16_t version) {
    int ret = 0;
    noidea_packet_metadata_t *meta = NULL;
    int chunk_len = header_len + data_len;
    uint8_t *chunk = malloc(chunk_len);
    if (!chunk) {
        fprintf(stderr, "Failed to allocate memory for metadata\n");
        return -1;
    }
    if (socket_recv(ictx, chunk, chunk_len, 0) < 0) {
        if (errno != EAGAIN)
            fprintf(stderr, "Failed to receive metadata\n");
        ret = -1;
        goto cleanup_metadata_capture;
    }
    if (version > 2)
        unscramble(1, chunk + header_len, data_len, chunk_len);
    else
        unscramble(0, chunk, chunk_len, chunk_len);

    meta = malloc(sizeof(*meta));
    if (!meta) {
        fprintf(stderr, "Failed to allocate memory for metadata packet\n");
        ret = -1;
        goto cleanup_metadata_capture;
    }

    meta->timecode = header_len >= 8 ? GetQWLE(chunk, 0) : 0;
    size_t xml_len = data_len;
    while (xml_len && chunk[header_len + xml_len - 1] == 0) xml_len--;
    meta->size = xml_len >= META_MAX_LEN ? META_MAX_LEN - 1 : xml_len;
    memcpy(meta->data, chunk + header_len, meta->size);
    meta->data[meta->size] = '\0';

    noidea_packet_t metadata_packet = {NDI_DATA_METADATA, meta};
    if (ictx->callback(&metadata_packet, ictx->user_data) < 0) {
        fprintf(stderr, "Callback failed for metadata packet\n");
        ret = -1;
        goto cleanup_metadata_capture;
    }

cleanup_metadata_capture:
    free(chunk);
    free_metadata(meta);
    return errno == EAGAIN ? -EAGAIN : ret;
}

int noidea_recv_capture(noidea_recv_ctx_t ctx) {
    internal_recv_ctx_t *ictx = ctx;
    int ret = 0;
    errno = 0;

    if (!ictx) {
        fprintf(stderr, "Invalid NDI receive context\n");
        return -1;
    }

    if (!ictx->metadata_is_sent) {
        fprintf(stderr, "Metadata not sent yet\n");
        return -1;
    }

    if (ictx->socket_fd <= 0) {
        fprintf(stderr, "Socket is not connected\n");
        return -1;
    }

    if (ictx->is_nonblocking && !ictx->buffer) {
        ictx->buffer = malloc(EXTRA_BUFFER_SIZE);
        if (!ictx->buffer) {
            fprintf(stderr, "Failed to allocate memory for read/write buffer\n");
            return -1;
        }
        ictx->size = EXTRA_BUFFER_SIZE;
        ictx->received_size = 0;
    }
    ictx->offset = 0;

    uint8_t header[PACKET_HEADER_SIZE];
    const char close_command[] = "_close/>";
    const size_t prefix_size = sizeof(close_command) - 1;
    if (socket_recv(ictx, header, prefix_size, 0) < 0) {
        ret = errno == EAGAIN ? -EAGAIN : -1;
        goto cleanup_capture;
    }
    if (memcmp(header, close_command, prefix_size) == 0) {
        socket_close(ictx);
        ret = -1;
        goto cleanup_capture;
    }
    if (socket_recv(ictx, header + prefix_size, sizeof(header) - prefix_size, 0) < 0) {
        ret = errno == EAGAIN ? -EAGAIN : -1;
        goto cleanup_capture;
    }

    uint16_t version = GetBLE(header, 0);
    uint8_t id = GetBLE(header, 1);
    uint16_t packet_type = GetWLE(header, 2);
    uint32_t header_len = GetDWLE(header, 4);
    uint32_t data_len = GetDWLE(header, 8);

    if (id != 0x80) {
        ret = -1;
        goto cleanup_capture;
    }

    switch (packet_type) {
    case NDI_DATA_VIDEO: {
        ret = process_video_packet(ictx, header_len, data_len, version);
        break;
    }
    case NDI_DATA_AUDIO: {
        ret = process_audio_packet(ictx, header_len, data_len, version);
        break;
    }
    case NDI_DATA_METADATA: {
        ret = process_metadata_packet(ictx, header_len, data_len, version);
        break;
    }
    default:
        fprintf(stderr, "Error: Unknown packet type\n");
        ret = -1;
        break;
    }

cleanup_capture:
    if (ictx->buffer && errno != EAGAIN) {
        free(ictx->buffer);
        ictx->buffer = NULL;
        ictx->size = 0;
        ictx->received_size = 0;
    }
    return ret;
}

int noidea_recv_wait_capture(noidea_recv_ctx_t ctx, int timeout_ms) {
    if (socket_wait(ctx, timeout_ms) < 0)
        return -1;
    return noidea_recv_capture(ctx);
}

void noidea_recv_free_packet(noidea_packet_t *noidea_packet) {
    switch (noidea_packet->type) {
    case NDI_DATA_VIDEO:
        free_video((noidea_packet_video_t *)noidea_packet->packet);
        break;
    case NDI_DATA_AUDIO:
        free_audio((noidea_packet_audio_t *)noidea_packet->packet);
        break;
    case NDI_DATA_METADATA:
        free_metadata((noidea_packet_metadata_t *)noidea_packet->packet);
        break;
    default:
        fprintf(stderr, "Unknown packet type to free\n");
        break;
    }

    free(noidea_packet);
}
