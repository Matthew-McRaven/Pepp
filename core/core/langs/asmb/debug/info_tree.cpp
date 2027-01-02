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
#include <string>
#include <unordered_map>
#include <utility>
#include <variant>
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
                            pepp::bts::RangeList{symbol, std::move(ranges), section});
      continue;
    }
    const auto &range = ranges.front();
    tree.append_attribute(block, DW_AT_low_pc, DW_FORM_addr,
                          pepp::bts::SectionedAddress{symbol, range.lower(), section});
    // A DW_AT_high_pc of constant class is an offset from DW_AT_low_pc (DWARF 5 Section 2.17.2).
    tree.append_attribute(block, DW_AT_high_pc, DW_FORM_data4, u64{range.upper() - range.lower() + 1});
  }
}
} // namespace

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
