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
// Computes a 16-bit CRC bit by bit and with a nibble table, using shifts, `^` and `&` on unsigned values.
static const unsigned char message[] = "123456789";

// The CRC of each nibble, for the polynomial 0x1021.
static const unsigned short table[16] = {0x0000, 0x1021, 0x2042, 0x3063, 0x4084, 0x50A5, 0x60C6, 0x70E7,
                                         0x8108, 0x9129, 0xA14A, 0xB16B, 0xC18C, 0xD1AD, 0xE1CE, 0xF1EF};

static unsigned short crc_bitwise(const unsigned char *data, int length) {
  unsigned short crc = 0xFFFF;
  for (int i = 0; i < length; ++i) {
    crc ^= (unsigned)data[i] << 8;
    for (int bit = 0; bit < 8; ++bit) {
      if (crc & 0x8000) crc = (unsigned short)((crc << 1) ^ 0x1021);
      else crc = (unsigned short)(crc << 1);
    }
  }
  return crc;
}

static unsigned short crc_nibbles(const unsigned char *data, int length) {
  unsigned short crc = 0xFFFF;
  for (int i = 0; i < length; ++i) {
    const unsigned char high = data[i] >> 4;
    const unsigned char low = data[i] & 0x0F;
    crc = (unsigned short)((crc << 4) ^ table[(crc >> 12) ^ high]);
    crc = (unsigned short)((crc << 4) ^ table[(crc >> 12) ^ low]);
  }
  return crc;
}

int main(void) {
  const int length = (int)sizeof message - 1;
  const unsigned short crc = crc_bitwise(message, length);
  if (crc != crc_nibbles(message, length)) return -1;
  return (int)crc;
}
