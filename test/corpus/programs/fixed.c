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
// Low-pass filters samples in fixed point (8 fractional bits), applying signed `/` and `%` by 8 and 10 to each output.
static const int samples[24] = {40, 52, -18, -60, -33, 7,  58,  21, -45, -5,  30, -27,
                                49, 60, -52, 14,  36,  -9, -41, 2,  55,  -16, 23, 48};

int main(void) {
  const int gain = 96; // 0.375
  int output = 0;
  int quotient_remainder_sum = 0;
  long energy = 0;
  for (int i = 0; i < 24; ++i) {
    const int input = samples[i] * 256;
    output += (int)(((long)(input - output) * gain) >> 8);
    quotient_remainder_sum += output / 8 + output % 8;
    quotient_remainder_sum += output / 10 - output % 10;
    energy += ((long)output * output) >> 8;
  }
  const int scaled_energy = (int)((energy / 10) >> 8);
  return quotient_remainder_sum + scaled_energy;
}
