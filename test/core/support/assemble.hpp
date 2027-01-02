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
#pragma once
#include <catch.hpp>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>
#include "core/compile/symbol/entry.hpp"
#include "core/driver/asmb_driver.hpp"
#include "core/formats/dwarf/line_table.hpp"
#include "core/formats/elf/packed_ops.hpp"

namespace asmb_test {

using namespace pepp::tc;

template <typename Config = Pep10DriverOptions>
DriverResult assemble(std::string text, const FormattingOptions &formatting = {}) {
  return pepp::tc::assemble(DriverOptions{Config{}}, formatting, std::move(text));
}

// Returns a copy of a section's bytes.
inline std::vector<u8> bytes_of(DriverResult &result, std::string_view section) {
  REQUIRE(result.diagnostics.count() == 0);
  return std::visit(
      [&](const auto &file) {
        const auto index = pepp::bts::find_named_section(*file, section);
        REQUIRE(index != 0);
        const auto bytes = pepp::bts::section_bytes(*file, index);
        return std::vector<u8>(bytes.begin(), bytes.end());
      },
      result.elf()->elf);
}

// Returns the rows of each line table whose primary file has the given name, in section order.
inline std::vector<std::vector<pepp::bts::LineRow>> line_tables(DriverResult &result, const std::string &name) {
  REQUIRE(result.elf() != nullptr);
  const auto tables = std::visit([](const auto &file) { return pepp::bts::read_line_tables(*file); },
                                 pepp::bts::to_input_elf(result.elf()->elf));
  REQUIRE(tables.has_value());
  std::vector<std::vector<pepp::bts::LineRow>> ret;
  for (auto [it, last] = tables->equal_range(name); it != last; ++it)
    ret.emplace_back(it->second.rows().begin(), it->second.rows().end());
  return ret;
}

inline u64 value_of(const DriverResult &result, const char *symbol) {
  const auto *entry = result.context->symbol_table().get(symbol);
  REQUIRE(entry);
  return numeric_value(*entry);
}

} // namespace asmb_test
