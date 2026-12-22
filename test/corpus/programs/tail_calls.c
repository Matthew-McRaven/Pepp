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
// Recurses in tail position. `cc` lowers each `/` and `%` to a compiler-rt call.
static int gcd(int a, int b) { return b == 0 ? a : gcd(b, a % b); }

static int sum_digits(int n, int sum) {
  if (n == 0) return sum;
  return sum_digits(n / 10, sum + n % 10);
}

int main(void) { return gcd(1071, 462) * 100 + sum_digits(12345, 0); }
