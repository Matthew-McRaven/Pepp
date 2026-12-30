/*
 * Copyright (c) 2026 J. Stanley Warford, Matthew McRaven
 *
 * This file is part of Pepp.
 *
 * Pepp is free software; you can redistribute it and/or modify it under
 * the terms of the GNU General Public License as published by the Free
 * Software Foundation; either version 3, or (at your option) any later
 * version.
 *
 * Pepp is distributed in the hope that it will be useful, but WITHOUT ANY
 * WARRANTY; without even the implied warranty of MERCHANTABILITY or
 * FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License
 * for more details.
 *
 * Under Section 7 of GPL version 3, you are granted additional
 * permissions described in the GCC Runtime Library Exception, version
 * 3.1, as published by the Free Software Foundation.
 *
 * You should have received a copy of the GNU General Public License and
 * a copy of the GCC Runtime Library Exception along with this program;
 * see the files LICENSE and COPYING.RUNTIME respectively.  If not, see
 * <https://www.gnu.org/licenses/>.
 */
#include "../local-stdio.h"

// In crt1.s. Returns the number of bytes written, or a negated Linux error number.
long _write(int descriptor, const void *buffer, size_t count);

static void put_output(char c, FILE *stream) { _write(1, &c, 1); }
static void put_error(char c, FILE *stream) { _write(2, &c, 1); }

static FILE output = {put_output}, error = {put_error};
// TODO: buffer stdout, and flush it in exit().
FILE *const stdout = &output, *const stderr = &error;
