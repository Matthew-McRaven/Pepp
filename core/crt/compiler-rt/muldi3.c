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
// Signed and unsigned multiplication agree in the low 64 bits of the product.
long long __muldi3(long long a, long long b) {
  unsigned long long multiplicand = (unsigned long long)a, multiplier = (unsigned long long)b, product = 0;
  while (multiplier) {
    if (multiplier & 1) product += multiplicand;
    multiplicand <<= 1;
    multiplier >>= 1;
  }
  return (long long)product;
}
