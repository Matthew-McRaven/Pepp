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
#include <fuzztest/fuzztest.h>
#include <gtest/gtest.h>
#include <climits>
#include <string>

namespace {
// Overflows a signed integer only after the input starts with "FUZZ", so finding it requires coverage feedback.
int Checksum(const std::string &text) {
  volatile int value = INT_MAX;
  if (text.size() >= 4 && text[0] == 'F' && text[1] == 'U' && text[2] == 'Z' && text[3] == 'Z') value = value + 1;
  return value;
}

void ChecksumNeverOverflows(const std::string &text) { Checksum(text); }
} // namespace

FUZZ_TEST(Smoke, ChecksumNeverOverflows);
