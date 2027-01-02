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

#include "core/langs/asmb/debug/info_tree.hpp"
#include <algorithm>
#include <map>
#include <set>
#include <string>
#include <unordered_map>
#include <utility>
#include <variant>
#include "core/compile/ir_machine/attr/symbol.hpp"
#include "core/compile/symbol/entry.hpp"
#include "core/langs/asmb/object/elf_symbol.hpp"

namespace {
// Returns the entry of a symbol with an address in the program, or null if there is none (e.g., after inlining).
const pepp::core::symbol::Entry *find_placed_symbol(const pepp::core::symbol::SymbolTable &table,
                                                    std::string_view name) {
  const auto *entry = table.get(name);
  return entry && location_of(*entry) ? entry : nullptr;
}

// Returns the symbol of an address or size, the function of a frame base or object, or otherwise an empty string.
std::string_view symbol_of(const pepp::bts::DebugInfoTree::Value &value) {
  if (const auto *address = std::get_if<pepp::bts::SectionedAddress>(&value)) return address->symbol;
  else if (const auto *size = std::get_if<pepp::bts::SymbolSize>(&value)) return size->symbol;
  else if (const auto *base = std::get_if<pepp::bts::FrameBase>(&value)) return base->function;
  else if (const auto *object = std::get_if<pepp::bts::FrameObject>(&value)) return object->function;
  else return {};
}

// Returns the lexical blocks enclosing a scope, the scope itself included.
std::vector<pepp::bts::DebugInfoTreeID> enclosing_blocks(const pepp::bts::DebugInfoTree &tree,
                                                         pepp::tc::support::DebugScopeID scope) {
  std::vector<pepp::bts::DebugInfoTreeID> ret;
  for (pepp::bts::DebugInfoTreeID id{scope.value}; tree[id].tag == pepp::bts::Tags::DW_TAG_lexical_block;
       id = tree[id].parent)
    ret.push_back(id);
  return ret;
}

// Returns each block's address ranges. A range spans any line of unknown scope between two of the block's lines.
std::map<pepp::bts::DebugInfoTreeID, std::vector<pepp::core::Interval<u64>>>
block_ranges(const pepp::bts::DebugInfoTree &tree, const pepp::tc::asmb::detail::SizedFunction &function) {
  std::map<pepp::bts::DebugInfoTreeID, std::vector<pepp::core::Interval<u64>>> ret;
  std::vector<pepp::bts::DebugInfoTreeID> previous_blocks;
  for (const auto &[scope, addresses] : function.scopes) {
    auto blocks = enclosing_blocks(tree, scope);
    for (const auto block : blocks) {
      auto &ranges = ret[block];
      if (std::ranges::contains(previous_blocks, block)) ranges.back() = pepp::core::hull(ranges.back(), addresses);
      else ranges.push_back(addresses);
    }
    previous_blocks = std::move(blocks);
  }
  return ret;
}

// Appends the address attributes of each lexical block having code (DWARF 5 Section 3.5).
void append_block_ranges(pepp::bts::DebugInfoTree &tree, const pepp::tc::asmb::detail::SizedFunction &function) {
  using enum pepp::bts::AttributeNames;
  using enum pepp::bts::AttributeForms;
  const std::string symbol{function.symbol->name};
  const u16 section = pepp::tc::asmb::elf_section_of(*function.symbol);
  for (auto &[block, ranges] : block_ranges(tree, function)) {
    if (ranges.size() > 1) {
      tree.append_attribute(block, DW_AT_ranges, DW_FORM_sec_offset,
                            pepp::bts::RangeList{.symbol = symbol, .ranges = std::move(ranges), .section = section});
      continue;
    }
    const auto &range = ranges.front();
    tree.append_attribute(block, DW_AT_low_pc, DW_FORM_addr,
                          pepp::bts::SectionedAddress{.symbol = symbol, .offset = range.lower(), .section = section});
    // A DW_AT_high_pc of constant class is an offset from DW_AT_low_pc (DWARF 5 Section 2.17.2).
    tree.append_attribute(block, DW_AT_high_pc, DW_FORM_data4, u64{range.upper() - range.lower() + 1});
  }
}

// A label declared @notype is code if its line is an instruction (Sections 3.3, 3.6 and 4.1).
pepp::bts::Tags tag_of(const pepp::core::symbol::Entry &entry) {
  using enum pepp::bts::Tags;
  using enum pepp::bts::SymbolType;
  if (entry.is_constant()) return DW_TAG_constant;
  const auto type = pepp::tc::asmb::elf_type_of(entry);
  const auto *location = location_of(entry);
  const bool is_code = type == STT_FUNC || (type == STT_NOTYPE && location && location->is_code);
  if (!is_code) return DW_TAG_variable;
  return pepp::tc::asmb::elf_size_of(entry) != 0 ? DW_TAG_subprogram : DW_TAG_label;
}

// Returns the declarations of constants and placed symbols, ordered by physical line.
std::vector<std::pair<const pepp::core::symbol::Entry *, pepp::tc::support::SourceLocation>>
symbol_declarations(const std::vector<pepp::tc::asmb::Section> &prog) {
  std::vector<std::pair<const pepp::core::symbol::Entry *, pepp::tc::support::SourceLocation>> ret;
  for (const auto &[desc, lines] : prog) {
    for (const auto &line : lines) {
      const auto *declaration = line->typed_attribute<pepp::tc::SymbolDeclaration>();
      if (!declaration || !declaration->entry) continue;
      const auto &entry = *declaration->entry;
      if (pepp::tc::asmb::is_local_label(entry) || (!entry.is_constant() && !location_of(entry))) continue;
      ret.emplace_back(&entry, line->location);
    }
  }
  std::ranges::stable_sort(ret, {}, [](const auto &symbol) { return symbol.second.physical_line(); });
  return ret;
}

void append_definition(pepp::bts::DebugInfoTree &tree, const pepp::core::symbol::Entry &entry,
                       pepp::tc::asmb::DeclarationCoordinates coordinates) {
  using enum pepp::bts::AttributeNames;
  using enum pepp::bts::AttributeForms;
  using enum pepp::bts::Tags;
  const auto tag = tag_of(entry);
  const auto id = tree.append_child(tree.root(), tag);
  tree.append_attribute(id, DW_AT_name, DW_FORM_string, std::string(entry.name));
  tree.append_attribute(id, DW_AT_decl_file, DW_FORM_udata, u64{coordinates.file});
  tree.append_attribute(id, DW_AT_decl_line, DW_FORM_udata, u64{coordinates.line});
  const pepp::bts::SectionedAddress address{.symbol = std::string(entry.name),
                                            .offset = numeric_value(entry),
                                            .section = pepp::tc::asmb::elf_section_of(entry)};
  // Section 4.1 item 10. Section 7.5.5 recommends DW_FORM_udata over DW_FORM_data<n> for integers.
  if (tag == DW_TAG_constant) tree.append_attribute(id, DW_AT_const_value, DW_FORM_udata, numeric_value(entry));
  // Section 4.1 item 4.
  else if (tag == DW_TAG_variable) tree.append_attribute(id, DW_AT_location, DW_FORM_exprloc, address);
  // Sections 3.3.3 and 3.6.
  else tree.append_attribute(id, DW_AT_low_pc, DW_FORM_addr, address);
  // Sections 3.3.1 and 4.1 item 2.
  const bool is_external = entry.binding != pepp::core::symbol::Binding::Local;
  tree.append_attribute(id, DW_AT_external, DW_FORM_flag, u64{is_external});
  // A DW_AT_high_pc of constant class is an offset from DW_AT_low_pc (Section 2.17.2).
  if (tag == DW_TAG_subprogram)
    tree.append_attribute(id, DW_AT_high_pc, DW_FORM_udata, pepp::tc::asmb::elf_size_of(entry));
}

std::vector<std::string_view> undefined_names(const pepp::core::symbol::SymbolTable &table) {
  std::vector<pepp::core::symbol::Entry *> entries;
  pepp::core::symbol::enumerate(table, entries);
  std::vector<std::string_view> ret;
  for (const auto &entry : entries)
    if (entry->is_undefined()) ret.push_back(entry->name);
  std::ranges::sort(ret);
  return ret;
}
} // namespace

pepp::bts::DebugInfoTree pepp::tc::asmb::detail::symbol_tree(const std::vector<Section> &prog,
                                                             const pepp::core::symbol::SymbolTable &table,
                                                             DebugFileTable &file_table) {
  using enum pepp::bts::AttributeNames;
  using enum pepp::bts::AttributeForms;
  pepp::bts::DebugInfoTree ret;
  // The first SymbolLine of a macro expansion redeclares the label on the invocation.
  std::set<const pepp::core::symbol::Entry *> seen;
  for (const auto &[entry, location] : symbol_declarations(prog))
    if (seen.insert(entry).second) append_definition(ret, *entry, file_table.coordinates(location));
  // Section 4.1 item 3. A global definition with DW_AT_external in this or another unit supplies the variable's value.
  for (const auto name : undefined_names(table)) {
    const auto id = ret.append_child(ret.root(), pepp::bts::Tags::DW_TAG_variable);
    ret.append_attribute(id, DW_AT_name, DW_FORM_string, std::string(name));
    ret.append_flag(id, DW_AT_external);
    ret.append_flag(id, DW_AT_declaration);
  }
  return ret;
}

pepp::bts::DebugInfoTree pepp::tc::asmb::detail::resolve_values(pepp::bts::DebugInfoTree tree,
                                                                const pepp::core::symbol::SymbolTable &table,
                                                                bits::span<const SizedFunction> functions,
                                                                DebugFileTable &file_table) {
  std::unordered_map<std::string_view, const SizedFunction *> functions_by_name;
  for (const auto &function : functions) functions_by_name.emplace(function.symbol->name, &function);
  const auto offset_of = [&](const pepp::bts::FrameObject &object) {
    return functions_by_name.at(object.function)->object_offsets[object.index];
  };
  const auto is_unplaced = [&](const pepp::bts::DebugInfoTree::Attribute &attribute) {
    const auto symbol = symbol_of(attribute.value);
    if (!symbol.empty() && !find_placed_symbol(table, symbol)) return true;
    const auto *object = std::get_if<pepp::bts::FrameObject>(&attribute.value);
    return object && !offset_of(*object);
  };
  for (auto &entry : tree.entries()) {
    std::erase_if(entry.attributes, is_unplaced);
    for (auto &attribute : entry.attributes) {
      if (auto *address = std::get_if<pepp::bts::SectionedAddress>(&attribute.value)) {
        const auto &symbol = *find_placed_symbol(table, address->symbol);
        address->offset = numeric_value(symbol);
        address->section = elf_section_of(symbol);
      } else if (const auto *size = std::get_if<pepp::bts::SymbolSize>(&attribute.value))
        attribute.value = functions_by_name.at(size->symbol)->size;
      else if (auto *object = std::get_if<pepp::bts::FrameObject>(&attribute.value))
        object->offset = *offset_of(*object);
      else if (const auto *file = std::get_if<pepp::bts::SourceFile>(&attribute.value))
        attribute.value = u64{file_table.file_number(support::SourceFileID{file->id})};
    }
  }
  for (const auto &function : functions) append_block_ranges(tree, function);
  return tree;
}
