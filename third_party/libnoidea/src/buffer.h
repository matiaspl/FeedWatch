// SPDX-License-Identifier: LGPL-2.1-or-later
/*****************************************************************************
 * buffer.h: helper functions for dealing with bytes
 *****************************************************************************
 * Copyright © 2025 libnoidea authors and VideoLAN
 *
 * Authors: Ahmed Hamed <ahmedhamed3699@gmail.com>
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

#ifndef NOIDEA_BUFFER_H
#define NOIDEA_BUFFER_H

#include <stdint.h>
#include <stddef.h>
#include <string.h>

#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
#define BIGENDIAN 1
#endif

static inline uint16_t bswap16(uint16_t x) {
    return (x << 8) | (x >> 8);
}

static inline uint32_t bswap32(uint32_t x) {
    return ((x & 0x000000FF) << 24)
         | ((x & 0x0000FF00) <<  8)
         | ((x & 0x00FF0000) >>  8)
         | ((x & 0xFF000000) >> 24);
}

static inline uint64_t bswap64(uint64_t x) {
    return ((x & 0x00000000000000FFULL) << 56)
         | ((x & 0x000000000000FF00ULL) << 40)
         | ((x & 0x0000000000FF0000ULL) << 24)
         | ((x & 0x00000000FF000000ULL) <<  8)
         | ((x & 0x000000FF00000000ULL) >>  8)
         | ((x & 0x0000FF0000000000ULL) >> 24)
         | ((x & 0x00FF000000000000ULL) >> 40)
         | ((x & 0xFF00000000000000ULL) >> 56);
}

static inline uint8_t GetBLE(const void *buffer, size_t offset) {
    uint8_t x;
    memcpy(&x, (uint8_t *)buffer + offset, sizeof(x));
    return x;
}

static inline uint16_t GetWLE(const void *buffer, size_t offset) {
    uint16_t x;
    memcpy(&x, (uint8_t *)buffer + offset, sizeof(x));
#ifdef BIGENDIAN
    x = bswap16(x);
#endif
    return x;
}

static inline uint32_t GetDWLE(const void *buffer, size_t offset) {
    uint32_t x;
    memcpy(&x, (uint8_t *)buffer + offset, sizeof(x));
#ifdef BIGENDIAN
    x = bswap32(x);
#endif
    return x;
}

static inline uint64_t GetQWLE(const void *buffer, size_t offset) {
    uint64_t x;
    memcpy(&x, (uint8_t *)buffer + offset, sizeof(x));
#ifdef BIGENDIAN
    x = bswap64(x);
#endif
    return x;
}

static inline void SetBLE(void *buffer, size_t offset, uint8_t x) {
    memcpy((uint8_t *)buffer + offset, &x, sizeof(x));
}

static inline void SetWLE(void *buffer, size_t offset, uint16_t x) {
#ifdef BIGENDIAN
    x = bswap16(x);
#endif
    memcpy((uint8_t *)buffer + offset, &x, sizeof(x));
}

static inline void SetDWLE(void *buffer, size_t offset, uint32_t x) {
#ifdef BIGENDIAN
    x = bswap32(x);
#endif
    memcpy((uint8_t *)buffer + offset, &x, sizeof(x));
}

static inline void SetQWLE(void *buffer, size_t offset, uint64_t x) {
#ifdef BIGENDIAN
    x = bswap64(x);
#endif
    memcpy((uint8_t *)buffer + offset, &x, sizeof(x));
}

#endif // NOIDEA_BUFFER_H
