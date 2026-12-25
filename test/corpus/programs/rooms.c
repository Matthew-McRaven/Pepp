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
// Uses local records only through their fields. Each load has a stored value on every path, so no store is needed once
// the loads are gone.
struct room {
  int width;
  int depth;
  int height;
};

struct totals {
  int upstairs;
  int volume;
};

static int volume_of(int width, int depth, int floor) {
  struct room room;
  room.width = width;
  room.depth = depth;
  room.height = 8;
  if (floor == 0) room.height += 4;
  return room.width * room.depth * room.height;
}

int main(void) {
  struct totals totals;
  totals.upstairs = 0;
  totals.volume = 0;
  for (int i = 1; i <= 6; ++i) {
    const int floor = i % 3;
    if (floor > 0) totals.upstairs += 1;
    totals.volume += volume_of(i, i + 1, floor);
  }
  return totals.volume * 10 + totals.upstairs;
}
