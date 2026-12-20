// SPDX-License-Identifier: LGPL-2.1-or-later
/*****************************************************************************
 * recv.h: NDI receiver interface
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

#ifndef NOIDEA_RECV_H
#define NOIDEA_RECV_H

#include <noidea/packet.h>

#if defined(_WIN32) && !defined(NOIDEA_STATIC)
# ifdef NOIDEA_EXPORT
#  define NOIDEA_API __declspec(dllexport)
# else // !NOIDEA_EXPORT
#  define NOIDEA_API __declspec(dllimport)
# endif // !NOIDEA_EXPORT
#endif // WIN32 && !NOIDEA_STATIC

#ifndef NOIDEA_API
# define NOIDEA_API
#endif

typedef void *noidea_recv_ctx_t;
typedef int (*noidea_data_cb)(noidea_packet_t *noidea_packet, void *user_data);

NOIDEA_API noidea_recv_ctx_t noidea_recv_create(noidea_opts *opts, noidea_data_cb callback, void *user_data, int is_nonblocking);

NOIDEA_API int noidea_recv_connect(noidea_recv_ctx_t ctx);
NOIDEA_API int noidea_recv_is_connected(noidea_recv_ctx_t ctx);
NOIDEA_API int noidea_recv_close(noidea_recv_ctx_t ctx);

NOIDEA_API int noidea_recv_get_socket_fd(noidea_recv_ctx_t ctx);
NOIDEA_API int noidea_recv_which_events(noidea_recv_ctx_t ctx);
NOIDEA_API int noidea_recv_capture(noidea_recv_ctx_t ctx);
NOIDEA_API int noidea_recv_wait_capture(noidea_recv_ctx_t ctx, int timeout_ms);
/* Select the proxy before sending the initial metadata handshake. */
NOIDEA_API int noidea_recv_set_low_bandwidth(noidea_recv_ctx_t ctx);
NOIDEA_API int noidea_recv_send_metadata(noidea_recv_ctx_t ctx);

NOIDEA_API void noidea_recv_free_packet(noidea_packet_t *packet);

#endif // NOIDEA_RECV_H
