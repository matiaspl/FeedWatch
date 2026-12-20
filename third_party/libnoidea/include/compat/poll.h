// SPDX-License-Identifier: LGPL-2.1-or-later
/*****************************************************************************
 * poll.h: Compatibility header for poll function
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

#ifndef COMPAT_POLL_H
#define COMPAT_POLL_H

int poll(struct pollfd *fds, unsigned nfds, int timeout);

#endif // COMPAT_POLL_H
