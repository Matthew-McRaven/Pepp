/*
 * Copyright (c) 2026 J. Stanley Warford, Matthew McRaven
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

// The configuration of umm_malloc for Pep/10 and LP64 hosts. Before this header,
// include a libc file which defines size_t.

#pragma once

typedef unsigned char uint8_t;
typedef unsigned short uint16_t;
// No standard type has exactly 32 bits on both Pep/10 and an LP64 host.
typedef unsigned _BitInt(32) uint32_t;
typedef unsigned long long uint64_t;

#define NULL ((void *)0)
#define INT16_MAX 32767

#define UMM_INTEGRITY_CHECK

// Empty, since Pepp has no __attribute__. The structs need no packing, as uint16_t and uint8_t
// members leave no padding.
#define UMM_H_ATTPACKSUF
