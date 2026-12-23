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
// Packs colors into 16-bit pixels and blends each with the next, narrowing and widening their channels.
static const unsigned char colors[8][3] = {{255, 128, 0}, {0, 64, 255},   {200, 200, 200}, {17, 99, 180},
                                           {90, 250, 33}, {240, 12, 120}, {64, 64, 64},    {133, 7, 201}};

// Returns a pixel built from the high 5 bits of red, 6 of green and 5 of blue, with red in the top bits.
static unsigned short pack(unsigned char red, unsigned char green, unsigned char blue) {
  return (unsigned short)(((unsigned)(red >> 3) << 11) | ((unsigned)(green >> 2) << 5) | (blue >> 3));
}

// Stores the red, green and blue of a pixel as bytes, with zeros in the low bits that pack dropped.
static void unpack(unsigned short pixel, unsigned char *channels) {
  channels[0] = (pixel >> 11) << 3;
  channels[1] = ((pixel >> 5) & 0x3F) << 2;
  channels[2] = (pixel & 0x1F) << 3;
}

static unsigned short blend(unsigned short first, unsigned short second) {
  unsigned char first_channels[3];
  unsigned char second_channels[3];
  unpack(first, first_channels);
  unpack(second, second_channels);
  const unsigned char red = (first_channels[0] + second_channels[0]) / 2;
  const signed char half_difference = (second_channels[1] - first_channels[1]) / 2;
  const unsigned char green = first_channels[1] + half_difference;
  const unsigned char blue = (first_channels[2] * 3 + second_channels[2]) / 4;
  return pack(red, green, blue);
}

int main(void) {
  unsigned short checksum = 0;
  for (int i = 0; i < 8; ++i) {
    const int next = (i + 1) % 8;
    const unsigned short first = pack(colors[i][0], colors[i][1], colors[i][2]);
    const unsigned short second = pack(colors[next][0], colors[next][1], colors[next][2]);
    checksum = (unsigned short)((checksum << 1) ^ blend(first, second));
  }
  return checksum & 0x7FFF;
}
