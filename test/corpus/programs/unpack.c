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
// Unpacks LZSS-compressed text into a buffer a bit at a time and checksums the result.
#define BUFFER_SIZE 512
#define SIZE_BITS 10
#define OFFSET_BITS 8
#define LENGTH_BITS 4
#define SHORTEST_MATCH 3

// The most significant bit of each byte comes first. The stream starts with the unpacked size in SIZE_BITS bits. A 1
// bit precedes a literal byte. A 0 bit precedes a match, stored as offset - 1 in OFFSET_BITS bits and then
// length - SHORTEST_MATCH in LENGTH_BITS bits.
static const unsigned char packed[] = {
    0x64, 0x2e, 0x17, 0x5b, 0x6d, 0xc2, 0x41, 0x31, 0x9d, 0x48, 0x2e, 0x17, 0x2b, 0x2d, 0xce, 0xe7, 0x75, 0xb9,
    0x59, 0x64, 0x16, 0xfb, 0x5c, 0xb2, 0x41, 0x74, 0xb2, 0xdb, 0x6e, 0x16, 0x5b, 0x95, 0x86, 0xe8, 0x0f, 0x38,
    0x50, 0x8c, 0xa6, 0x42, 0x3f, 0x11, 0xb5, 0xa2, 0xd3, 0x67, 0xb4, 0x09, 0x4e, 0x66, 0x25, 0x8b, 0x65, 0xbe,
    0xee, 0x4a, 0xeb, 0xb5, 0x86, 0xd9, 0x76, 0xb2, 0x9b, 0xc6, 0xdf, 0x70, 0xb2, 0xdb, 0xa5, 0x92, 0x0b, 0x30,
    0x8c, 0x02, 0xce, 0x62, 0x0b, 0x1d, 0xb2, 0xdf, 0x73, 0xb2, 0xd9, 0x03, 0x09, 0x6e, 0xb7, 0xdb, 0xac, 0xa1,
    0xa4, 0x2b, 0x80, 0xc6, 0x00, 0x61, 0x0a, 0xba, 0x58, 0x6d, 0xd6, 0xb9, 0x05, 0xb2, 0xcb, 0x76, 0xb2, 0xdb,
    0x24, 0x13, 0x79, 0xa4, 0x80, 0xc6, 0x16, 0x3b, 0x2d, 0xba, 0xe8, 0x1f, 0x0b, 0x4d, 0xb2, 0xd9, 0x69, 0xb7,
    0x59, 0xc3, 0xd5, 0x35, 0x0f, 0x7d, 0xde, 0xc3, 0x72, 0xb7, 0x01, 0xc1, 0x5a, 0x0d, 0xb2, 0x66, 0xf8, 0x82,
    0xe6, 0x6d, 0x5a, 0x0e, 0x3a, 0x71, 0x12, 0xaf, 0x3d, 0x00, 0x78, 0x01, 0xa1, 0x44, 0xa1, 0xb9, 0xbb, 0x82,
    0x41, 0x31, 0x96, 0x0e, 0x4c, 0x18, 0xa4, 0xf4, 0xb9, 0xc8, 0x26, 0x70, 0xa0};

struct bit_reader {
  const unsigned char *next;
  const unsigned char *end;
  unsigned char mask; // A single set bit at the position to read in *next.
};

// Returns the next bit, or -1 past the end of the stream.
static int read_bit(struct bit_reader *in) {
  if (in->next == in->end) return -1;
  const int bit = (*in->next & in->mask) != 0;
  in->mask >>= 1;
  if (!in->mask) {
    in->mask = 0x80;
    ++in->next;
  }
  return bit;
}

// Returns the next bits as a number, most significant first, or -1 if the stream ends before supplying them all.
static int read_bits(struct bit_reader *in, int count) {
  int value = 0;
  while (count-- > 0) {
    const int bit = read_bit(in);
    if (bit < 0) return -1;
    value = (value << 1) | bit;
  }
  return value;
}

// Writes the unpacked text into the buffer and returns its size. Returns -1 if the stream is truncated, declares more
// bytes than the buffer holds, or contains a match starting before the buffer or ending past the declared size.
static int unpack(struct bit_reader *in, unsigned char *out, int capacity) {
  const int size = read_bits(in, SIZE_BITS);
  if (size < 0 || size > capacity) return -1;
  int written = 0;
  while (written < size) {
    const int literal = read_bit(in);
    if (literal < 0) return -1;
    else if (literal) {
      const int byte = read_bits(in, 8);
      if (byte < 0) return -1;
      out[written++] = (unsigned char)byte;
    } else {
      const int offset_minus_one = read_bits(in, OFFSET_BITS);
      const int extra = read_bits(in, LENGTH_BITS);
      if (offset_minus_one < 0 || extra < 0) return -1;
      const int offset = offset_minus_one + 1;
      const int length = extra + SHORTEST_MATCH;
      if (offset > written || length > size - written) return -1;
      // Copy one byte at a time, since a match longer than its offset reads bytes that it wrote itself.
      for (int i = 0; i < length; ++i, ++written) out[written] = out[written - offset];
    }
  }
  return size;
}

int main(void) {
  static unsigned char text[BUFFER_SIZE];
  struct bit_reader in = {packed, packed + sizeof packed, 0x80};
  const int size = unpack(&in, text, BUFFER_SIZE);
  if (size < 0) return -1;

  int low = 0;
  int high = 0;
  for (int i = 0; i < size; ++i) {
    low = (low + text[i]) % 251;
    high = (high + low) % 127;
  }
  return (high * 256 + low) ^ size;
}
