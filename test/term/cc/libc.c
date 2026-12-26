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
#include <ctype.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

// The memory-mapped output port, which the OS exports.
extern volatile unsigned char charOut;

int main(void) {
  char number[4];
  size_t length;
  memcpy(number, "65x", sizeof number);
  length = strlen(number);
  charOut = (unsigned char)atoi(number);
  charOut = (unsigned char)('0' + length);
  charOut = isdigit(number[0]) && !isdigit(number[2]) ? 'y' : 'n';
  return 0;
}
