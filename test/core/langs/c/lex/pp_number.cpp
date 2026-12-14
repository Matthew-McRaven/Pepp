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

#include <array>
#include <catch/catch.hpp>
#include <random>
#include <string_view>
#include "core/langs/c/lex/pp_number.hpp"
#include "core/langs/c/options.hpp"
#include "core/math/bitmanip/strings.hpp"

TEST_CASE("C preprocessing numbers", "[scope:core][scope:core.langs][kind:unit][arch:*]") {
  using namespace pepp::tc::c;

  SECTION("recognizes prefixes in C17/C23 dialects") {
    struct Case {
      std::string_view text;
      std::size_t length;
    };
    constexpr Case cases[] = {
        {"", 0}, {"x", 0}, {".", 0}, {".5", 2}, {"1e+2", 4}, {"0x1p-3", 6}, {"1+2", 1}, {"1'", 1},
        {"1'$", 1}, {"1$", 2}, {"1\xCF\x80", 3}, {"1\\u00E9", 7}, {"1\xC2", 1}, {"1\\u", 1},
        {"1\xC3\x8E+2", 3}, {"1\\u00CE+2", 7}, {"1\\u00CEe+2", 10},
    };
    for (const auto &[text, length] : cases) {
      CAPTURE(text);
      CHECK(pp_number_length(text, CStd::C17) == length);
      CHECK(pp_number_length(text, CStd::C23) == length);
    }
    CHECK(pp_number_length("1'_a", CStd::C17) == 1);
    CHECK(pp_number_length("1'_a", CStd::C23) == 4);
    CHECK(pp_number_length("1'e+2", CStd::C23) == 3);
  }

  // TODO: better off as a fuzz test when we move to that.
  SECTION("Avoids out-of-bounds access") {
    std::mt19937 random(0);
    std::array<char, 8> bytes{};
    for (std::size_t sample = 0; sample < 4096; ++sample) {
      for (auto &byte : bytes) byte = static_cast<char>(random());
      if (sample % 2 == 0) bytes[0] = '1';
      else if (sample % 3 == 0) {
        bytes[0] = '.';
        bytes[1] = '5';
      }
      const std::string_view text(bytes.data(), sample % (bytes.size() + 1));
      const auto length = pp_number_length(text, CStd::C23);
      CAPTURE(text);
      REQUIRE(length <= text.size());
      if (length == 0) continue;
      const auto first_digit = text.starts_with('.') ? 1u : 0u;
      REQUIRE(length > first_digit);
      CHECK(bits::is_ascii_digit(text[first_digit]));
    }
  }
}
