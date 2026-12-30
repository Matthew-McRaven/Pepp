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

#include "core/formats/elf/string_table_builder.hpp"
#include <catch.hpp>
#include <map>
#include <string>
#include <string_view>
#include <vector>

TEST_CASE("String tables share the tails of names", "[scope:core][scope:core.formats][kind:unit][arch:*]") {
  using namespace std::literals;
  // A null ends a name, so "main\0" shares the offset of "main".
  const std::string table = "\0\u00E9\0x\0domain\0"s;
  const std::map<std::string_view, u32> offsets{{"", 0},     {"\u00E9", 1},   {"x", 4},  {"domain", 6},
                                                {"main", 8}, {"main\0"sv, 8}, {"in", 10}};
  const auto names = GENERATE(std::vector<std::string_view>{"in", "domain", "", "main", "x", "main", "\u00E9"},
                              std::vector<std::string_view>{"\u00E9", "x", "main\0"sv, "domain", "main", "in", ""});
  pepp::bts::StringTableBuilder builder;
  std::vector<u32> indices;
  for (const auto name : names) indices.push_back(builder.add(name));
  const auto bytes = builder.finalize();
  CHECK(std::string(bytes.begin(), bytes.end()) == table);
  for (std::size_t it = 0; const auto name : names) CHECK(builder.offset(indices[it++]) == offsets.at(name));
}
