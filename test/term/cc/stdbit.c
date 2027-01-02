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
#include <stdbit.h>
#include <stdlib.h>

static_assert(__STDC_VERSION_STDBIT_H__ == 202311L && __STDC_ENDIAN_LITTLE__ != __STDC_ENDIAN_BIG__);

static void check(int condition) {
  if (!condition) abort();
}

// Checks each function of one type on 0, only 1 bits and 0b0010...0110.
#define DEFINE_CHECK(suffix, type)                                                                                     \
  static void check_##suffix(void) {                                                                                   \
    const unsigned width = 8 * sizeof(type);                                                                           \
    const type ones = (type) - 1, high = (type)((type)1 << (width - 3)), mixed = high | 6;                             \
    check(stdc_leading_zeros_##suffix(0) == width && stdc_leading_zeros_##suffix(mixed) == 2);                         \
    check(stdc_leading_ones_##suffix(ones) == width && stdc_leading_ones_##suffix((type)~mixed) == 2);                 \
    check(stdc_trailing_zeros_##suffix(0) == width && stdc_trailing_zeros_##suffix(mixed) == 1);                       \
    check(stdc_trailing_ones_##suffix(ones) == width && stdc_trailing_ones_##suffix((type)~mixed) == 1);               \
    check(stdc_first_leading_zero_##suffix(ones) == 0 && stdc_first_leading_zero_##suffix((type)~mixed) == 3);         \
    check(stdc_first_leading_one_##suffix(0) == 0 && stdc_first_leading_one_##suffix(mixed) == 3);                     \
    check(stdc_first_trailing_zero_##suffix(ones) == 0 && stdc_first_trailing_zero_##suffix((type)~mixed) == 2);       \
    check(stdc_first_trailing_one_##suffix(0) == 0 && stdc_first_trailing_one_##suffix(mixed) == 2);                   \
    check(stdc_count_zeros_##suffix(0) == width && stdc_count_zeros_##suffix(mixed) == width - 3);                     \
    check(stdc_count_ones_##suffix(ones) == width && stdc_count_ones_##suffix(mixed) == 3);                            \
    check(!stdc_has_single_bit_##suffix(0) && stdc_has_single_bit_##suffix(high));                                     \
    check(!stdc_has_single_bit_##suffix(mixed));                                                                       \
    check(stdc_bit_width_##suffix(0) == 0 && stdc_bit_width_##suffix(mixed) == width - 2);                             \
    check(stdc_bit_floor_##suffix(0) == 0 && stdc_bit_floor_##suffix(mixed) == high);                                  \
    check(stdc_bit_ceil_##suffix(0) == 1 && stdc_bit_ceil_##suffix(high) == high);                                     \
    check(stdc_bit_ceil_##suffix(mixed) == (type)(high << 1) && stdc_bit_ceil_##suffix(ones) == 0);                    \
  }

DEFINE_CHECK(uc, unsigned char)
DEFINE_CHECK(us, unsigned short)
DEFINE_CHECK(ui, unsigned)
DEFINE_CHECK(ul, unsigned long)
DEFINE_CHECK(ull, unsigned long long)

// Checks each type-generic macro, and that stdc_bit_floor and stdc_bit_ceil return the type of the argument.
#define CHECK_GENERIC(type)                                                                                            \
  do {                                                                                                                 \
    const type value = 6;                                                                                              \
    const unsigned width = 8 * sizeof(type);                                                                           \
    check(stdc_leading_zeros(value) == width - 3 && stdc_leading_ones(value) == 0);                                    \
    check(stdc_trailing_zeros(value) == 1 && stdc_trailing_ones(value) == 0);                                          \
    check(stdc_first_leading_zero(value) == 1 && stdc_first_leading_one(value) == width - 2);                          \
    check(stdc_first_trailing_zero(value) == 1 && stdc_first_trailing_one(value) == 2);                                \
    check(stdc_count_zeros(value) == width - 2 && stdc_count_ones(value) == 2);                                        \
    check(!stdc_has_single_bit(value) && stdc_bit_width(value) == 3);                                                  \
    check(_Generic(stdc_bit_floor(value), type: stdc_bit_floor(value) == 4, default: 0));                              \
    check(_Generic(stdc_bit_ceil(value), type: stdc_bit_ceil(value) == 8, default: 0));                                \
  } while (0)

int main(void) {
  static const unsigned short two_bytes = 1;
  const struct {
    unsigned field : 5;
  } bits = {20};
  check_uc();
  check_us();
  check_ui();
  check_ul();
  check_ull();
  CHECK_GENERIC(unsigned char);
  CHECK_GENERIC(unsigned short);
  CHECK_GENERIC(unsigned);
  CHECK_GENERIC(unsigned long);
  CHECK_GENERIC(unsigned long long);
  CHECK_GENERIC(unsigned _BitInt(8));
  CHECK_GENERIC(unsigned _BitInt(16));
  CHECK_GENERIC(unsigned _BitInt(32));
  CHECK_GENERIC(unsigned _BitInt(64));
  check(stdc_bit_floor(bits.field) == 16);
  check(*(const unsigned char *)&two_bytes == (__STDC_ENDIAN_NATIVE__ == __STDC_ENDIAN_LITTLE__));
  return 0;
}
