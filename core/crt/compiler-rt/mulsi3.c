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
// Signed and unsigned multiplication agree in the low 32 bits of the product.
long __mulsi3(long a, long b) {
  unsigned long multiplicand = (unsigned long)a, multiplier = (unsigned long)b, product = 0;
  while (multiplier) {
    if (multiplier & 1) product += multiplicand;
    multiplicand <<= 1;
    multiplier >>= 1;
  }
  return (long)product;
}
