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
int scale(int value);
// An inline definition exports no symbol. The linker takes quadruple from quadruple.pep.
inline int quadruple(int value) { return value << 2; }
// The memory-mapped output port, which the OS exports.
extern volatile unsigned char charOut;
// The linker fills in these pointers, since other objects define scale and quadruple.
int (*scale_pointer)(int) = scale;
int (*quadruple_pointer)(int) = quadruple;
int main(void) {
  charOut = (unsigned char)(quadruple_pointer(scale_pointer(1)) + 'A');
  return 0;
}
