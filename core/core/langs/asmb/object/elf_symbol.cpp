/*
 * Copyright (c) 2023-2026 J. Stanley Warford, Matthew McRaven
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
#include "core/langs/asmb/object/elf_symbol.hpp"
#include <optional>
#include <variant>
#include "core/compile/symbol/entry.hpp"
#include "core/compile/symbol/symbol_table.hpp"
#include "core/formats/elf/enums_sections.hpp"
#include "core/langs/asmb/ir_program.hpp"
#include "core/math/bitmanip/enums.hpp"

namespace {
using namespace pepp::core::symbol;

// Returns the first .type or .size along a chain of aliases, starting at the entry.
template <typename T> std::optional<T> declared(const Entry &entry, std::optional<T> Entry::*member) {
  if (entry.*member) return entry.*member;
  else if (const auto *alias = std::get_if<Alias>(&entry.value)) return declared(*alias->target, member);
  return std::nullopt;
}
} // namespace

pepp::bts::SymbolType pepp::tc::asmb::elf_type_of(const core::symbol::Entry &entry) noexcept {
  using enum bts::SymbolType;
  using enum core::symbol::Type;
  if (const auto type = declared(entry, &Entry::declared_type)) {
    switch (*type) {
    case Function: return STT_FUNC;
    case Object: return STT_OBJECT;
    case NoType: return STT_NOTYPE;
    }
  }
  const auto &target = aliased_symbol(entry);
  // As in GNU as, a symbol set from `.` has no type.
  if (std::holds_alternative<std::monostate>(target.value) || is_location_counter(target)) return STT_NOTYPE;
  const auto *location = std::get_if<Location>(&target.value);
  return location && location->is_code ? STT_FUNC : STT_OBJECT;
}

u64 pepp::tc::asmb::elf_size_of(const core::symbol::Entry &entry) noexcept {
  if (const auto size = declared(entry, &Entry::declared_size)) return *size;
  const auto &value = aliased_symbol(entry).value;
  // As in GNU as, a code label without .SIZE has size 0. A data label keeps its line's size, which mmio.hpp reads.
  if (const auto *location = std::get_if<Location>(&value)) return location->is_code ? 0 : location->size;
  else if (const auto *constant = std::get_if<Constant>(&value)) return constant->bytes;
  else if (const auto *common = std::get_if<Common>(&value)) return common->size;
  return 0;
}

u64 pepp::tc::asmb::elf_value_of(const core::symbol::Entry &entry) noexcept {
  // The st_value of a symbol in SHN_COMMON is its alignment.
  if (const auto *common = std::get_if<Common>(&entry.value)) return common->alignment;
  return numeric_value(entry);
}

u16 pepp::tc::asmb::elf_section_of(const core::symbol::Entry &entry) noexcept {
  using enum bts::SectionIndices;
  const auto &value = aliased_symbol(entry).value;
  if (const auto *location = std::get_if<Location>(&value))
    return SectionDescriptor::section_base_index + location->section;
  else if (std::holds_alternative<Constant>(value)) return bits::to_underlying(SHN_ABS);
  else if (std::holds_alternative<Common>(value)) return bits::to_underlying(SHN_COMMON);
  return bits::to_underlying(SHN_UNDEF);
}

bool pepp::tc::asmb::is_local_label(const core::symbol::Entry &entry) noexcept {
  return entry.binding == core::symbol::Binding::Local && entry.name.starts_with(".L");
}
