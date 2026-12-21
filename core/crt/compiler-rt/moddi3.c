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
 * along long with this program.  If not, see <https://www.gnu.org/licenses/>.
 *
 * As a special exception, if you link this library with other files to
 * produce an executable, this library does not by itself cause the
 * resulting executable to be covered by the GNU General Public License.
 * This exception does not invalidate any other reason why the executable
 * file might be covered by the GNU General Public License.
 */
#include "int_lib.h"

// The remainder takes the sign of the dividend.
long long __moddi3(long long a, long long b) {
  const unsigned long long magnitude_a = a < 0 ? 0ull - (unsigned long long)a : (unsigned long long)a;
  const unsigned long long magnitude_b = b < 0 ? 0ull - (unsigned long long)b : (unsigned long long)b;
  const unsigned long long remainder = __udivmoddi4(magnitude_a, magnitude_b, 1);
  return a < 0 ? (long long)(0ull - remainder) : (long long)remainder;
}
