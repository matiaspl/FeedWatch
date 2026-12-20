// SPDX-License-Identifier: LGPL-2.1-or-later
/*****************************************************************************
 * packet.h: NDI packet definitions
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

#ifndef NOIDEA_PACKET_H
#define NOIDEA_PACKET_H

#include <stdint.h>
#include <stddef.h>

#define NDI_NUM_DATA_POINTERS 16
#define META_MAX_LEN 256

#define NDI_FOURCC(a, b, c, d) \
    ((uint32_t)(a) | ((uint32_t)(b) << 8) \
    | ((uint32_t)(c) << 16) | ((uint32_t)(d) << 24))

#define NDI_FOURCC_SPEEDHQ  NDI_FOURCC('S','H','Q','2')  // SpeedHQ 4:2:2 video codec
// #define NDI_FOURCC_H264     NDI_FOURCC('h','2','6','4')  // H.264/AVC video codec
// #define NDI_FOURCC_HEVC     NDI_FOURCC('h','e','v','c')  // HEVC/H.265 video codec

#define NDI_FOURCC_FOWT     NDI_FOURCC('f','o','w','t')  // 32-bit float PCM audio
#define NDI_FOURCC_SOWT     NDI_FOURCC('s','o','w','t')  // 16-bit signed PCM audio

typedef enum noidea_data_type {
    NDI_DATA_VIDEO,
    NDI_DATA_AUDIO,
    NDI_DATA_METADATA
} noidea_data_type_t;

typedef enum noidea_tally_state {
    NDI_TALLY_NONE,
    NDI_TALLY_PREVIEW,
    NDI_TALLY_LIVE
} noidea_tally_state_t;

typedef struct {
    const char *host;
    uint16_t port;
    noidea_tally_state_t initial_tally_state;
} noidea_opts;

typedef struct {
    noidea_data_type_t type;
    void *packet;
} noidea_packet_t;

typedef struct {
    uint64_t timecode;

    uint32_t fourcc;
    uint32_t width;
    uint32_t height;
    uint32_t fps_num;
    uint32_t fps_den;

    uint8_t *data;
    size_t size;

    /* 0 is a full frame, 1 and 2 are the first and second fields. */
    uint32_t field;
} noidea_packet_video_t;

typedef struct {
    uint64_t timecode;

    /*
     * 'fowt' : 32-bit floating point per sample
     * 'sowt' : 16-bit signed integer per sample
     */
    uint32_t fourcc;
    uint32_t num_samples;
    uint32_t num_channels;
    uint32_t sample_rate;
    uint8_t *data[NDI_NUM_DATA_POINTERS];
} noidea_packet_audio_t;

typedef struct {
    uint64_t timecode;

    char data[META_MAX_LEN];
    size_t size;
} noidea_packet_metadata_t;

#endif // NOIDEA_PACKET_H
