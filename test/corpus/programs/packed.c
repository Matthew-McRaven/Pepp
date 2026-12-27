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
// Accesses members at odd offsets in an array of packed records, and adds the bytes of a file read by #embed.
#pragma pack(1)
struct packed_record {
  char tag;
  _BitInt(32) value;
  short count;
};
#pragma pack()

static struct packed_record records[4];

static const unsigned char bytes[] = {
#embed "packed.bin"
};

int main(void) {
  const int record_count = sizeof records / sizeof records[0];
  for (int i = 0; i < record_count; ++i) {
    records[i].tag = (char)(i + 1);
    records[i].value = (_BitInt(32))100003 * (i + 1);
    records[i].count = (short)(-300 * i);
  }
  _BitInt(32) sum = 0;
  for (int i = 0; i < record_count; ++i) sum += records[i].tag * records[i].value + records[i].count;
  for (unsigned i = 0; i < sizeof bytes; ++i) sum += bytes[i];
  return (int)(sum % 10007) + (int)sizeof records;
}
