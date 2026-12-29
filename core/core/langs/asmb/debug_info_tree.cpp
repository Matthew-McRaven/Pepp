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

#include "core/langs/asmb/debug_info_tree.hpp"
#include <string>
#include <unordered_map>
#include <utility>
#include <variant>
#include "core/compile/symbol/entry.hpp"
#include "core/compile/symbol/value.hpp"

namespace {
// Returns the symbol of an address or size, the function of a frame base or object, or otherwise an empty string.
std::string_view symbol_of(const pepp::bts::DebugInfoTree::Value &value) {
  if (const auto *address = std::get_if<pepp::bts::SymbolAddress>(&value)) return address->symbol;
  else if (const auto *size = std::get_if<pepp::bts::SymbolSize>(&value)) return size->symbol;
  else if (const auto *base = std::get_if<pepp::bts::FrameBase>(&value)) return base->function;
  else if (const auto *object = std::get_if<pepp::bts::FrameObject>(&value)) return object->function;
  else return {};
}
} // namespace

const pepp::core::symbol::Entry *pepp::tc::asmb::detail::find_placed_symbol(const pepp::core::symbol::LeafTable &table,
                                                                            std::string_view name) {
  using pepp::core::symbol::Type;
  const auto entry = table.get(name);
  if (!entry || (*entry)->is_undefined() || !(*entry)->value) return nullptr;
  const auto type = (*entry)->value->type();
  return type == Type::Code || type == Type::Object ? entry->get() : nullptr;
}

pepp::bts::DebugInfoTree pepp::tc::asmb::detail::resolve_values(pepp::bts::DebugInfoTree tree,
                                                                const pepp::core::symbol::LeafTable &table,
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
      if (auto *address = std::get_if<pepp::bts::SymbolAddress>(&attribute.value))
        address->offset = find_placed_symbol(table, address->symbol)->value->value()();
      else if (const auto *size = std::get_if<pepp::bts::SymbolSize>(&attribute.value))
        attribute.value = functions_by_name.at(size->symbol)->size;
      else if (auto *object = std::get_if<pepp::bts::FrameObject>(&attribute.value))
        object->offset = *offset_of(*object);
      else if (const auto *file = std::get_if<pepp::bts::SourceFile>(&attribute.value))
        attribute.value = u64{file_table.file_number(support::SourceFileID{file->id})};
    }
  }
  return tree;
}
