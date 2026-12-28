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
// Each inclusion redefines assert by the current state of NDEBUG (C23 7.2p1), so this header has no include guard.
#undef assert
#ifdef NDEBUG
#define assert(...) ((void)0)
#else
_Noreturn void __assert_func(const char *file, int line, const char *function, const char *expression);
#define assert(...) ((__VA_ARGS__) ? (void)0 : __assert_func(__FILE__, __LINE__, __func__, #__VA_ARGS__))
#endif

#if __STDC_VERSION__ >= 202311L
#define __STDC_VERSION_ASSERT_H__ 202311L
// Before C23, static_assert is not a keyword.
#elif __STDC_VERSION__ >= 201112L
#define static_assert _Static_assert
#endif
