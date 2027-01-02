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
#include <string>
#include <string_view>
#include "core/formats/dwarf/die_tree.hpp"
#include "core/formats/dwarf/enum_names.hpp"
#include "fmt/format.h"

namespace c_debug_info_test {

// Returns the attribute's value, writing a reference to an entry as <ID>.
inline std::string value_text(const pepp::bts::DebugInfoTree::Attribute &attribute) {
  using namespace pepp::bts;
  const auto &value = attribute.value;
  if (const auto *string = std::get_if<std::string>(&value)) return fmt::format("\"{}\"", *string);
  else if (const auto *entry = std::get_if<DebugInfoTreeID>(&value)) return fmt::format("<{}>", entry->value);
  else if (const auto *address = std::get_if<SectionedAddress>(&value)) return "address of " + address->symbol;
  else if (const auto *size = std::get_if<SymbolSize>(&value)) return "size of " + size->symbol;
  else if (const auto *base = std::get_if<FrameBase>(&value)) return "frame of " + base->function;
  else if (const auto *object = std::get_if<FrameObject>(&value))
    return fmt::format("object {} of {}", object->index, object->function);
  else if (const auto *file = std::get_if<SourceFile>(&value)) return fmt::format("file {}", file->id);
  else if (const auto *offset = std::get_if<SectionOffset>(&value))
    return fmt::format("{}+{}", offset->section, offset->offset);
  const u64 number = std::get<u64>(value);
  if (attribute.specification.name == AttributeNames::DW_AT_encoding)
    return to_string(static_cast<BaseTypeEncodings>(number));
  else if (attribute.specification.form == AttributeForms::DW_FORM_sdata)
    return std::to_string(static_cast<i64>(number));
  else return std::to_string(number);
}

// Returns a line per descendant of the entry, indented by depth.
inline std::string children_text(const pepp::bts::DebugInfoTree &tree, pepp::bts::DebugInfoTreeID parent,
                                 std::string_view indent = "") {
  std::string text;
  for (const auto id : tree[parent].children) {
    text += fmt::format("{}<{}> {}", indent, id.value, to_string(tree[id].tag).substr(7));
    for (const auto &attribute : tree[id].attributes)
      text += fmt::format(" {}={}", to_string(attribute.specification.name).substr(6), value_text(attribute));
    text += '\n' + children_text(tree, id, fmt::format("{}  ", indent));
  }
  return text;
}

} // namespace c_debug_info_test
