// SPDX-License-Identifier: LGPL-2.1-or-later
/*****************************************************************************
 * discovery.h: service discovery interface
 *****************************************************************************
 * Copyright © 2025 libnoidea authors and VideoLAN
 *
 * Authors: Jean-Baptiste Kempf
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

#ifndef NOIDEA_DISCOVERY_H
#define NOIDEA_DISCOVERY_H

typedef void *noidea_discovery_ctx_t;
typedef struct noidea_source {
    char *name;
    // Service instance name, as shown to users. NULL if not advertised.
    char *source_name;
    char *ip;
    uint16_t port;
} noidea_source_t;

// The source belongs to the library and is only valid for the duration of the
// call. Copy anything that needs to outlive it.
typedef void (*noidea_discovery_cb)(noidea_source_t *source, void *user_data);

#ifdef NOIDEA_EXT_DISCOVERY

noidea_discovery_ctx_t noidea_discovery_create(noidea_discovery_cb callback, void *user_data);
int noidea_discovery_start(noidea_discovery_ctx_t ctx);
int noidea_discovery_stop(noidea_discovery_ctx_t ctx);
void noidea_discovery_destroy(noidea_discovery_ctx_t ctx);
void noidea_list_sources(noidea_discovery_ctx_t discovery);

#endif // NOIDEA_EXT_DISCOVERY

#endif // NOIDEA_DISCOVERY_H
