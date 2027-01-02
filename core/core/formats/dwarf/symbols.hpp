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
#include <expected>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <vector>
#include "core/formats/dwarf/die.hpp"
#include "core/formats/dwarf/die_cu.hpp"
#include "core/formats/dwarf/enums.hpp"
#include "core/formats/dwarf/expression.hpp"
#include "core/formats/elf/packed_elf.hpp"
#include "core/formats/elf/packed_ops.hpp"
#include "core/integers.h"
#include "core/math/bitmanip/span.hpp"

namespace pepp::bts {

// A symbol defined in a compilation unit by a function (Section 3.3), a label (Section 3.6), a variable at a fixed
// address (DW_AT_location, Section 4.1 item 4), or a constant (DW_AT_const_value, Section 4.1 item 10).
struct DebugSymbol {
  // Points into .debug_info.
  std::string_view name;
  Tags tag;
  // The address of a function, label or variable, or the value of a constant.
  u64 value = 0;
  // DW_AT_external (Section 4.1 item 2).
  bool external = false;
  // From DW_AT_decl_line (Section 2.14). 0 if the entry has none.
  u64 line = 0;
  // The bytes of a function's code, or 0 if the entry gives no contiguous range (Section 2.17.2).
  u64 size = 0;
  bool operator==(const DebugSymbol &) const = default;
};

// The symbols defined and declared in one compilation unit.
struct UnitSymbols {
  // Points into .debug_info.
  std::string_view name;
  std::vector<DebugSymbol> symbols;
  // Names of non-defining declarations (Section 4.1 item 3). Points into .debug_info.
  std::vector<std::string_view> declarations;
};

namespace detail {
constexpr bool describes_symbol(Tags tag) {
  using enum Tags;
  return tag == DW_TAG_subprogram || tag == DW_TAG_label || tag == DW_TAG_variable || tag == DW_TAG_constant;
}

// Returns the bytes from DW_AT_low_pc to DW_AT_high_pc, or 0 if the entry lacks one of them.
inline u64 code_size(const DebugInfoEntry &entry) {
  const auto *low_pc = entry.find(AttributeNames::DW_AT_low_pc);
  const auto *high_pc = entry.find_attribute(AttributeNames::DW_AT_high_pc);
  if (!low_pc || !high_pc) return 0;
  // A high PC is an address or an offset from the low PC (Section 2.17.2).
  else if (high_pc->form == AttributeForms::DW_FORM_addr) return high_pc->value.number - low_pc->number;
  else return high_pc->value.number;
}
} // namespace detail

// Returns the symbols defined and declared in each compilation unit. Omits unnamed entries and definitions without a
// value (e.g., a label without DW_AT_low_pc).
template <ElfEndian E>
std::expected<std::vector<UnitSymbols>, std::string> read_symbols(bits::span<const u8> info,
                                                                  bits::span<const u8> abbrev) {
  using enum AttributeNames;
  const CompileUnitReader<E> units(info, abbrev);
  std::vector<UnitSymbols> ret;
  for (auto it = units.begin(); it != units.end(); ++it) {
    if (!*it) return std::unexpected(it->error());
    const auto reader = units.unit(it.offset());
    if (!reader) return std::unexpected(reader.error());
    const auto *unit_name = (*it)->find(DW_AT_name);
    auto &unit = ret.emplace_back(UnitSymbols{unit_name ? unit_name->string : std::string_view{}, {}});
    // Skip the unit's own entry, which is the first one (Section 7.5).
    for (auto entry_it = std::ranges::next(reader->begin()); entry_it != reader->end(); ++entry_it) {
      if (!*entry_it) return std::unexpected(entry_it->error());
      const auto &entry = **entry_it;
      const auto *name = entry.find(DW_AT_name);
      if (!name || name->string.empty()) continue;
      // A DW_FORM_flag of 0 means absent (Section 7.5.5).
      if (const auto *declaration = entry.find(DW_AT_declaration); declaration && declaration->number != 0) {
        // An incomplete type also has DW_AT_declaration (Section 5.7.1), but declares no symbol.
        if (detail::describes_symbol(entry.tag)) unit.declarations.push_back(name->string);
        continue;
      }
      std::optional<u64> value;
      switch (entry.tag) {
      case Tags::DW_TAG_subprogram: [[fallthrough]];
      case Tags::DW_TAG_label:
        if (const auto *low_pc = entry.find(DW_AT_low_pc)) value = low_pc->number;
        break;
      case Tags::DW_TAG_constant:
        if (const auto *constant = entry.find(DW_AT_const_value)) value = constant->number;
        break;
      case Tags::DW_TAG_variable:
        if (const auto *location = entry.find(DW_AT_location)) {
          const auto result = evaluate_location<E>(location->block, reader->address_size());
          if (result && result->kind == SimpleLocation::Kind::memory) value = result->value;
        }
        break;
      default: break;
      }
      if (!value) continue;
      const auto *external = entry.find(DW_AT_external);
      const auto *line = entry.find(DW_AT_decl_line);
      unit.symbols.push_back({.name = name->string,
                              .tag = entry.tag,
                              .value = *value,
                              .external = external && external->number != 0,
                              .line = line ? line->number : 0,
                              .size = entry.tag == Tags::DW_TAG_subprogram ? detail::code_size(entry) : 0});
    }
  }
  return ret;
}

// Returns the symbols defined and declared in each compilation unit of elf's .debug_info.
template <ElfBits B, ElfEndian E>
std::expected<std::vector<UnitSymbols>, std::string> read_symbols(const PackedElf<B, E> &elf) {
  return read_symbols<E>(section_bytes(elf, ".debug_info"), section_bytes(elf, ".debug_abbrev"));
}

} // namespace pepp::bts
