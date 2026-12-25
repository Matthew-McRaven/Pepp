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
// Repeats a `long` product and quotient of loop-invariant values. Only one arm of the `if` uses the excess.
static const int samples[8] = {12, -7, 30, 5, -22, 18, 41, -3};

static long scale(int gain, int divisor, int limit) {
  long total = 0;
  for (int i = 0; i < 8; ++i) {
    const long factor = (long)gain * gain;
    const long offset = factor / divisor;
    const long scaled = samples[i] * factor + offset;
    const long excess = scaled - limit;
    if (scaled > limit) total += excess / 2;
    else total += scaled;
  }
  return total;
}

int main(void) { return (int)(scale(190, 7, 9000) / 100); }
