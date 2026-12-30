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
#pragma once
#include <__stddef_size_t.h>

#define NULL ((void *)0)
#define EOF (-1)

typedef struct __file FILE;

// stdout and stderr write to the terminal.
extern FILE *const stdout;
extern FILE *const stderr;
// C23 7.23.1p4 requires stdout and stderr to be macros.
#define stdout stdout
#define stderr stderr

// The printf functions accept only %[#][hh|l][diuox], %c, %s and %p, and abort for any other conversion specification.
int fprintf(FILE *__restrict stream, const char *__restrict format, ...);
int printf(const char *__restrict format, ...);
int puts(const char *s);
int snprintf(char *__restrict s, size_t n, const char *__restrict format, ...);
int sprintf(char *__restrict s, const char *__restrict format, ...);
int vfprintf(FILE *__restrict stream, const char *__restrict format, __builtin_va_list arg);
int vprintf(const char *__restrict format, __builtin_va_list arg);
int vsnprintf(char *__restrict s, size_t n, const char *__restrict format, __builtin_va_list arg);

#if __STDC_VERSION__ >= 202311L
#define __STDC_VERSION_STDIO_H__ 202311L
#endif
