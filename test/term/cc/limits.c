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
#include <limits.h>
#include <stddef.h>
#include <stdint.h>

#define HAS_PROMOTED_TYPE(value, type) _Generic(value, __typeof__(+(type)0): 1, default: 0)

// C23 5.2.4.2.1p2 to p4 define the values and types.
#define CHECK_LIMITS(type, min, max, unsigned_type, unsigned_max)                                                      \
  _Static_assert(max == (unsigned_type)(-1) / 2 && min == -max - 1 && unsigned_max == (unsigned_type)(-1), #type);     \
  _Static_assert(HAS_PROMOTED_TYPE(max, type) && HAS_PROMOTED_TYPE(min, type), #type);                                 \
  _Static_assert(HAS_PROMOTED_TYPE(unsigned_max, unsigned_type), #unsigned_type)
#define CHECK_STDINT_LIMITS(NAME, name) CHECK_LIMITS(name##_t, NAME##_MIN, NAME##_MAX, u##name##_t, U##NAME##_MAX)
#define CHECK_CONSTANTS(NAME, name)                                                                                    \
  _Static_assert(HAS_PROMOTED_TYPE(NAME##_C(1), name##_t) && HAS_PROMOTED_TYPE(U##NAME##_C(1), u##name##_t), #name)

CHECK_LIMITS(signed char, SCHAR_MIN, SCHAR_MAX, unsigned char, UCHAR_MAX);
CHECK_LIMITS(short, SHRT_MIN, SHRT_MAX, unsigned short, USHRT_MAX);
CHECK_LIMITS(int, INT_MIN, INT_MAX, unsigned, UINT_MAX);
CHECK_LIMITS(long, LONG_MIN, LONG_MAX, unsigned long, ULONG_MAX);
CHECK_LIMITS(long long, LLONG_MIN, LLONG_MAX, unsigned long long, ULLONG_MAX);
CHECK_LIMITS(ptrdiff_t, PTRDIFF_MIN, PTRDIFF_MAX, size_t, SIZE_MAX);
_Static_assert(CHAR_MIN == ((char)-1 < 0 ? SCHAR_MIN : 0), "char");
_Static_assert(CHAR_MAX == ((char)-1 < 0 ? SCHAR_MAX : UCHAR_MAX), "char");
_Static_assert(HAS_PROMOTED_TYPE(WCHAR_MAX, wchar_t) && HAS_PROMOTED_TYPE(WCHAR_MIN, wchar_t), "wchar_t");

#define CHECK_STDINT_N(N)                                                                                              \
  _Static_assert(sizeof(int##N##_t) * CHAR_BIT == N && sizeof(int_fast##N##_t) * CHAR_BIT >= N, #N);                   \
  CHECK_STDINT_LIMITS(INT##N, int##N);                                                                                 \
  CHECK_STDINT_LIMITS(INT_LEAST##N, int_least##N);                                                                     \
  CHECK_STDINT_LIMITS(INT_FAST##N, int_fast##N);                                                                       \
  CHECK_CONSTANTS(INT##N, int##N)
CHECK_STDINT_N(8);
CHECK_STDINT_N(16);
CHECK_STDINT_N(32);
CHECK_STDINT_N(64);
CHECK_STDINT_LIMITS(INTPTR, intptr);
CHECK_STDINT_LIMITS(INTMAX, intmax);
CHECK_CONSTANTS(INTMAX, intmax);

#if INT_MIN >= 0 || UINT_MAX / 2 != INT_MAX || INT32_C(0x7fffffff) != INT32_MAX || UINTMAX_C(0) - 1 != UINTMAX_MAX
#error "#if cannot evaluate the limits"
#endif

#if __STDC_VERSION__ >= 202311L
_Static_assert(INT_WIDTH == sizeof(int) * CHAR_BIT && ULLONG_WIDTH == sizeof(long long) * CHAR_BIT, "width");
_Static_assert(INT_FAST16_WIDTH == sizeof(int_fast16_t) * CHAR_BIT && SIZE_WIDTH == sizeof(size_t) * CHAR_BIT, "width");
_Static_assert(sizeof(_BitInt(BITINT_MAXWIDTH)) * CHAR_BIT >= ULLONG_WIDTH, "BITINT_MAXWIDTH");
#endif

int main(void) { return 0; }
