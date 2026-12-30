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
#include <stdint.h>

#if __STDC_VERSION__ >= 202311L
#define __STDC_VERSION_STDBIT_H__ 202311L
#endif

#define __STDC_ENDIAN_LITTLE__ __ORDER_LITTLE_ENDIAN__
#define __STDC_ENDIAN_BIG__ __ORDER_BIG_ENDIAN__
#define __STDC_ENDIAN_NATIVE__ __BYTE_ORDER__

// Of the _BitInt types, C23 7.18 accepts only those as wide as a standard type.
#define __stdbit_select(function, value)                                                                               \
  _Generic((value),                                                                                                    \
      unsigned char: function##_uc,                                                                                    \
      unsigned short: function##_us,                                                                                   \
      unsigned int: function##_ui,                                                                                     \
      unsigned long: function##_ul,                                                                                    \
      unsigned long long: function##_ull,                                                                              \
      unsigned _BitInt(8): function##_uc,                                                                              \
      unsigned _BitInt(16): function##_us,                                                                             \
      unsigned _BitInt(32): function##_ul,                                                                             \
      unsigned _BitInt(64): function##_ull)

unsigned int stdc_leading_zeros_uc(unsigned char value);
unsigned int stdc_leading_zeros_us(unsigned short value);
unsigned int stdc_leading_zeros_ui(unsigned int value);
unsigned int stdc_leading_zeros_ul(unsigned long value);
unsigned int stdc_leading_zeros_ull(unsigned long long value);
#define stdc_leading_zeros(value) (__stdbit_select(stdc_leading_zeros, value)(value))

unsigned int stdc_leading_ones_uc(unsigned char value);
unsigned int stdc_leading_ones_us(unsigned short value);
unsigned int stdc_leading_ones_ui(unsigned int value);
unsigned int stdc_leading_ones_ul(unsigned long value);
unsigned int stdc_leading_ones_ull(unsigned long long value);
#define stdc_leading_ones(value) (__stdbit_select(stdc_leading_ones, value)(value))

unsigned int stdc_trailing_zeros_uc(unsigned char value);
unsigned int stdc_trailing_zeros_us(unsigned short value);
unsigned int stdc_trailing_zeros_ui(unsigned int value);
unsigned int stdc_trailing_zeros_ul(unsigned long value);
unsigned int stdc_trailing_zeros_ull(unsigned long long value);
#define stdc_trailing_zeros(value) (__stdbit_select(stdc_trailing_zeros, value)(value))

unsigned int stdc_trailing_ones_uc(unsigned char value);
unsigned int stdc_trailing_ones_us(unsigned short value);
unsigned int stdc_trailing_ones_ui(unsigned int value);
unsigned int stdc_trailing_ones_ul(unsigned long value);
unsigned int stdc_trailing_ones_ull(unsigned long long value);
#define stdc_trailing_ones(value) (__stdbit_select(stdc_trailing_ones, value)(value))

unsigned int stdc_first_leading_zero_uc(unsigned char value);
unsigned int stdc_first_leading_zero_us(unsigned short value);
unsigned int stdc_first_leading_zero_ui(unsigned int value);
unsigned int stdc_first_leading_zero_ul(unsigned long value);
unsigned int stdc_first_leading_zero_ull(unsigned long long value);
#define stdc_first_leading_zero(value) (__stdbit_select(stdc_first_leading_zero, value)(value))

unsigned int stdc_first_leading_one_uc(unsigned char value);
unsigned int stdc_first_leading_one_us(unsigned short value);
unsigned int stdc_first_leading_one_ui(unsigned int value);
unsigned int stdc_first_leading_one_ul(unsigned long value);
unsigned int stdc_first_leading_one_ull(unsigned long long value);
#define stdc_first_leading_one(value) (__stdbit_select(stdc_first_leading_one, value)(value))

unsigned int stdc_first_trailing_zero_uc(unsigned char value);
unsigned int stdc_first_trailing_zero_us(unsigned short value);
unsigned int stdc_first_trailing_zero_ui(unsigned int value);
unsigned int stdc_first_trailing_zero_ul(unsigned long value);
unsigned int stdc_first_trailing_zero_ull(unsigned long long value);
#define stdc_first_trailing_zero(value) (__stdbit_select(stdc_first_trailing_zero, value)(value))

unsigned int stdc_first_trailing_one_uc(unsigned char value);
unsigned int stdc_first_trailing_one_us(unsigned short value);
unsigned int stdc_first_trailing_one_ui(unsigned int value);
unsigned int stdc_first_trailing_one_ul(unsigned long value);
unsigned int stdc_first_trailing_one_ull(unsigned long long value);
#define stdc_first_trailing_one(value) (__stdbit_select(stdc_first_trailing_one, value)(value))

unsigned int stdc_count_zeros_uc(unsigned char value);
unsigned int stdc_count_zeros_us(unsigned short value);
unsigned int stdc_count_zeros_ui(unsigned int value);
unsigned int stdc_count_zeros_ul(unsigned long value);
unsigned int stdc_count_zeros_ull(unsigned long long value);
#define stdc_count_zeros(value) (__stdbit_select(stdc_count_zeros, value)(value))

unsigned int stdc_count_ones_uc(unsigned char value);
unsigned int stdc_count_ones_us(unsigned short value);
unsigned int stdc_count_ones_ui(unsigned int value);
unsigned int stdc_count_ones_ul(unsigned long value);
unsigned int stdc_count_ones_ull(unsigned long long value);
#define stdc_count_ones(value) (__stdbit_select(stdc_count_ones, value)(value))

_Bool stdc_has_single_bit_uc(unsigned char value);
_Bool stdc_has_single_bit_us(unsigned short value);
_Bool stdc_has_single_bit_ui(unsigned int value);
_Bool stdc_has_single_bit_ul(unsigned long value);
_Bool stdc_has_single_bit_ull(unsigned long long value);
#define stdc_has_single_bit(value) (__stdbit_select(stdc_has_single_bit, value)(value))

unsigned int stdc_bit_width_uc(unsigned char value);
unsigned int stdc_bit_width_us(unsigned short value);
unsigned int stdc_bit_width_ui(unsigned int value);
unsigned int stdc_bit_width_ul(unsigned long value);
unsigned int stdc_bit_width_ull(unsigned long long value);
#define stdc_bit_width(value) (__stdbit_select(stdc_bit_width, value)(value))

unsigned char stdc_bit_floor_uc(unsigned char value);
unsigned short stdc_bit_floor_us(unsigned short value);
unsigned int stdc_bit_floor_ui(unsigned int value);
unsigned long stdc_bit_floor_ul(unsigned long value);
unsigned long long stdc_bit_floor_ull(unsigned long long value);
// __typeof__ rejects a bit-field, so take the type of a comma expression.
#define stdc_bit_floor(value) ((__typeof__(((void)0, (value))))__stdbit_select(stdc_bit_floor, value)(value))

unsigned char stdc_bit_ceil_uc(unsigned char value);
unsigned short stdc_bit_ceil_us(unsigned short value);
unsigned int stdc_bit_ceil_ui(unsigned int value);
unsigned long stdc_bit_ceil_ul(unsigned long value);
unsigned long long stdc_bit_ceil_ull(unsigned long long value);
#define stdc_bit_ceil(value) ((__typeof__(((void)0, (value))))__stdbit_select(stdc_bit_ceil, value)(value))
