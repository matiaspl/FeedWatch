// SPDX-License-Identifier: LGPL-2.1-or-later
/*****************************************************************************
 * ndi.c: NDI example program
 *****************************************************************************
 * Copyright © 2025 libnoidea authors and VideoLAN
 *
 * Authors: Jean-Baptiste Kempf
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

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <errno.h>
#ifdef _WIN32
#include <winsock2.h>
#else
#include <sys/socket.h>
#endif

#include <noidea/noidea.h>
#include <extensions/discovery.h>

#ifdef HAVE_POLL
#include <poll.h>
#else
#include <compat/poll.h>
#endif

#define TIMEOUT_MS 5000

static int ndi_data_callback_func(noidea_packet_t *ndi_packet, void *user_data) {
    (void)user_data;

    switch (ndi_packet->type) {
    case NDI_DATA_VIDEO: {
        noidea_packet_video_t *video = (noidea_packet_video_t *)ndi_packet->packet;
        printf("Video data received (%dx%d).\n", video->width, video->height);
        break;
    }

    case NDI_DATA_AUDIO: {
        noidea_packet_audio_t *audio = (noidea_packet_audio_t *)ndi_packet->packet;
        printf("Audio data received (%d samples).\n", audio->num_samples);
        break;
    }

    case NDI_DATA_METADATA: {
        noidea_packet_metadata_t *meta = (noidea_packet_metadata_t *)ndi_packet->packet;
        printf("Metadata received: %.*s\n", (int)meta->size, meta->data);
        break;
    }
    default:
        fprintf(stderr, "Unknown NDI packet type received: %d\n", ndi_packet->type);
        return -1;
        break;
    }
    return 0;
}

#ifdef NOIDEA_EXT_DISCOVERY
static void ndi_mdns_callback_func(noidea_source_t *source, void *user_data) {
    (void)user_data;
    printf("Discovered Source: Name: %s Host: %s IP: %s Port: %i \n",
           source->source_name ? source->source_name : "(unknown)", source->name,
           source->ip, source->port);
}
#endif

int main(int argc, char *argv[]) {
    if (argc == 2) {
#ifdef NOIDEA_EXT_DISCOVERY
        if (!strcmp(argv[1], "list")) {
            noidea_discovery_ctx_t *ndi_discovery = noidea_discovery_create(ndi_mdns_callback_func, NULL);
            noidea_list_sources(ndi_discovery);
        }
#else
        fprintf(stderr, "Built without discovery support\n");
#endif
    } else if (argc != 3) {
        printf("ndi example decode utility \n");
        printf("ndi list - list NDI sources \n");
        printf("ndi 192.168.1.1 1234 - connect and decode from IP\n");
        printf("NDI® is a trademark of Vizrt NDI; unaffiliated with VideoLAN.\n");
    } else {
        noidea_opts opts = {
            .host = argv[1],
            .port = atoi(argv[2]),
            .initial_tally_state = NDI_TALLY_LIVE
        };
        noidea_recv_ctx_t ndi_ctx = noidea_recv_create(&opts, ndi_data_callback_func, NULL, 1);

        struct pollfd fd;
        while (noidea_recv_connect(ndi_ctx) < 0) {
            if (errno != EINPROGRESS) {
                fprintf(stderr, "Failed to connect to NDI source %s:%s\n", opts.host, argv[2]);
                noidea_recv_close(ndi_ctx);
                return 0;
            }
            
            fd.fd = noidea_recv_get_socket_fd(ndi_ctx);
            fd.events = noidea_recv_which_events(ndi_ctx);
            if (poll(&fd, 1, TIMEOUT_MS) < 0) {
                fprintf(stderr, "Failed to connect to NDI source %s:%s\n", opts.host, argv[2]);
                noidea_recv_close(ndi_ctx);
                return 0;
            }
            
            int status = 0;
            int ret = 0;
#ifdef _WIN32
            int len = sizeof(status);
            ret = getsockopt(fd.fd, SOL_SOCKET, SO_ERROR, (char *)&status, &len);
#else
            socklen_t len = sizeof(status);
            ret = getsockopt(fd.fd, SOL_SOCKET, SO_ERROR, &status, &len);
#endif
            if (ret < 0) {
                fprintf(stderr, "Failed to connect to NDI source %s:%s\n", opts.host, argv[2]);
                noidea_recv_close(ndi_ctx);
                return 0;
            }
            if (status == 0)
                break;
        }
        fprintf(stderr, "Connected to NDI source %s:%s\n", opts.host, argv[2]);

        while (noidea_recv_send_metadata(ndi_ctx) < 0) {
            if (errno != EAGAIN) {
                fputs("Failed to send metadata\n", stderr);
                noidea_recv_close(ndi_ctx);
                return 0;
            }

            fd.fd = noidea_recv_get_socket_fd(ndi_ctx);
            fd.events = noidea_recv_which_events(ndi_ctx);
            if (poll(&fd, 1, TIMEOUT_MS) < 0) {
                fputs("Failed to send metadata\n", stderr);
                noidea_recv_close(ndi_ctx);
                return 0;
            }
        }

        while (noidea_recv_is_connected(ndi_ctx)) {
            while (noidea_recv_wait_capture(ndi_ctx, TIMEOUT_MS) < 0) {
                if (errno != EAGAIN) {
                    fputs("Failed to receive data\n", stderr);
                    break;
                }

                fd.fd = noidea_recv_get_socket_fd(ndi_ctx);
                fd.events = noidea_recv_which_events(ndi_ctx);
                if (poll(&fd, 1, TIMEOUT_MS) < 0) {
                    fputs("Failed to receive data\n", stderr);
                    break;
                }
            }
        }
        noidea_recv_close(ndi_ctx);
    }

    return 0;
}
