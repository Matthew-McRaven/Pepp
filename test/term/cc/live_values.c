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
#define REPEAT_10(m, x) m(x##0) m(x##1) m(x##2) m(x##3) m(x##4) m(x##5) m(x##6) m(x##7) m(x##8) m(x##9)
#define REPEAT_50(m, x) REPEAT_10(m, x##0) REPEAT_10(m, x##1) REPEAT_10(m, x##2) REPEAT_10(m, x##3) REPEAT_10(m, x##4)
#define REPEAT_250(m, x) REPEAT_50(m, x##0) REPEAT_50(m, x##1) REPEAT_50(m, x##2) REPEAT_50(m, x##3) REPEAT_50(m, x##4)
#define DEFINE(x) unsigned v##x = *port;
#define UPDATE(x) v##x = (v##x << 1) ^ *port;
#define UPDATE_ALL REPEAT_250(UPDATE, 0)
#define UPDATE_ALL_10                                                                                                  \
  UPDATE_ALL UPDATE_ALL UPDATE_ALL UPDATE_ALL UPDATE_ALL UPDATE_ALL UPDATE_ALL UPDATE_ALL UPDATE_ALL UPDATE_ALL
#define WRITE(x) *port = v##x;

void update(volatile unsigned *port) {
  REPEAT_250(DEFINE, 0)
#ifdef TOO_MANY_VALUES
  REPEAT_50(DEFINE, 1)
  REPEAT_50(WRITE, 1)
#endif
  UPDATE_ALL_10 UPDATE_ALL_10 UPDATE_ALL_10 UPDATE_ALL_10 REPEAT_250(WRITE, 0)
}
