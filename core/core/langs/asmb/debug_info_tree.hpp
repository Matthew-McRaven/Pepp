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
#include <map>
#include <string_view>
#include <vector>
#include "core/compile/ir_machine/attr_symbol.hpp"
#include "core/compile/ir_machine/line_function.hpp"
#include "core/compile/symbol/leaf_table.hpp"
#include "core/formats/dwarf/abbrev.hpp"
#include "core/formats/dwarf/die_tree.hpp"
#include "core/integers.h"
#include "core/langs/asmb/debug_line.hpp"
#include "core/langs/asmb/debug_sections.hpp"
#include "core/langs/asmb/ir_program.hpp"
#include "core/math/bitmanip/span.hpp"

namespace pepp::tc::asmb {
namespace detail {
// Returns the byte size of each MachineFunction, keyed by the first symbol declared in it.
template <typename Address>
std::map<std::string_view, u64> function_sizes(bits::span<MachineIR *const> program,
                                               const IRMemoryAddressTable<Address> &addrs) {
  std::map<std::string_view, u64> ret;
  for (const auto *line : program) {
    if (line->type() != MachineFunction::TYPE) continue;
    std::string_view name;
    u64 size = 0;
    for (auto *child : line->children()) {
      const auto *declaration = child->template typed_attribute<SymbolDeclaration>();
      if (name.empty() && declaration && declaration->entry) name = declaration->entry->name;
      if (const auto it = addrs.find(child); it != addrs.cend()) size += it->second.size;
    }
    ret.emplace(name, size);
  }
  return ret;
}

// Returns the entry of a symbol with an address in the program, or null if there is none (e.g., after inlining).
const pepp::core::symbol::Entry *find_placed_symbol(const pepp::core::symbol::LeafTable &table, std::string_view name);

// Fills in each symbol's offset or size and each file number. Omits the attributes of symbols without an address.
pepp::bts::DebugInfoTree resolve_values(pepp::bts::DebugInfoTree tree, const pepp::core::symbol::LeafTable &table,
                                        const std::map<std::string_view, u64> &sizes, DebugFileTable &file_table);
} // namespace detail

// Write a tree from detail::resolve_values() as a compile unit, adding the attributes of Section 3.1.1.
template <pepp::bts::ElfBits B, pepp::bts::ElfEndian E>
void write_tree_unit(DwarfOutput<B, E> &out, pepp::bts::DebugInfoTree tree, std::string_view name,
                     size_t line_unit_offset, size_t range_list_offset, const pepp::core::symbol::LeafTable &table) {
  using enum pepp::bts::AttributeNames;
  using enum pepp::bts::AttributeForms;
  const auto root = tree.root();
  tree.append_attribute(root, DW_AT_stmt_list, DW_FORM_sec_offset,
                        pepp::bts::SectionOffset{out.line.name, line_unit_offset});
  tree.append_attribute(root, DW_AT_ranges, DW_FORM_sec_offset,
                        pepp::bts::SectionOffset{out.rnglists.name, range_list_offset});
  tree.append_attribute(root, DW_AT_name, DW_FORM_string, std::string(name));
  tree.append_attribute(root, DW_AT_comp_dir, DW_FORM_string, std::string(out.directory));
  tree.append_attribute(root, DW_AT_producer, DW_FORM_string, std::string(debugProducer));

  const pepp::bts::AbbreviationSet abbreviations(tree);
  const auto abbrev_offset = pepp::bts::write_abbreviations(out.abbrev.data, abbreviations.abbreviations());
  const auto fields = pepp::bts::write_compile_unit<E>(out.info.data, tree, abbreviations, out.address_size,
                                                       static_cast<u32>(abbrev_offset));
  auto &relocations = out.info.relocations;
  relocations.push_back({fields.abbrev_offset_field, out.abbrev.index, abbrev_offset, out.offset_relocation});
  for (const auto &[offset, value] : fields.section_offsets)
    relocations.push_back(
        {offset, pepp::bts::find_named_section(out.file, value.section), value.offset, out.offset_relocation});
  for (const auto &[offset, value] : fields.addresses)
    relocations.push_back(
        {offset, detail::find_placed_symbol(table, value.symbol)->section_index, value.offset, out.address_relocation});
}

} // namespace pepp::tc::asmb
