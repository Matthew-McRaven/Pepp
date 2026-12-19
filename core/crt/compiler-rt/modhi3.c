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
 *
 * As a special exception, if you link this library with other files to
 * produce an executable, this library does not by itself cause the
 * resulting executable to be covered by the GNU General Public License.
 * This exception does not invalidate any other reason why the executable
 * file might be covered by the GNU General Public License.
 */
#include "int_lib.h"

// The remainder takes the sign of the dividend.
int __modhi3(int a, int b) {
  const unsigned magnitude_a = a < 0 ? 0u - (unsigned)a : (unsigned)a;
  const unsigned magnitude_b = b < 0 ? 0u - (unsigned)b : (unsigned)b;
  const unsigned remainder = __udivmodhi4(magnitude_a, magnitude_b, 1);
  return a < 0 ? (int)(0u - remainder) : (int)remainder;
}
