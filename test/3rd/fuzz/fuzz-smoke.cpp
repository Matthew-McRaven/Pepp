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
#include <memory>
#include <string>

namespace {
// Overflows a signed integer when the input starts with "FUZZ".
void SignedOverflow(const std::string &text) {
  volatile int value = INT_MAX;
  if (text.starts_with("FUZZ")) value = value + 1;
}

// Reads one byte past a heap allocation when the input starts with "ASAN".
void HeapOverflow(const std::string &text) {
  if (!text.starts_with("ASAN")) return;
  const auto buffer = std::make_unique<char[]>(4);
  volatile char *bytes = buffer.get();
  [[maybe_unused]] volatile char past_end = bytes[4];
}
} // namespace

// The seeds hold each trigger, so both tests fail on their first input instead of waiting for coverage feedback.
FUZZ_TEST(Smoke, SignedOverflow).WithDomains(fuzztest::Arbitrary<std::string>()).WithSeeds({{"FUZZ"}});
FUZZ_TEST(Smoke, HeapOverflow).WithDomains(fuzztest::Arbitrary<std::string>()).WithSeeds({{"ASAN"}});
