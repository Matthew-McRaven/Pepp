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

#include "core/formats/dwarf/die_tree.hpp"
#include <algorithm>
#include <stdexcept>
#include <utility>

namespace {
bool form_holds(pepp::bts::AttributeForms form, const pepp::bts::DebugInfoTree::Value &value) {
  using enum pepp::bts::AttributeForms;
  if (std::holds_alternative<std::string>(value)) return form == DW_FORM_string;
  else if (std::holds_alternative<pepp::bts::DebugInfoTreeID>(value)) return form == DW_FORM_ref4;
  else if (std::holds_alternative<pepp::bts::SymbolSize>(value)) return form == DW_FORM_data4;
  else if (std::holds_alternative<pepp::bts::FrameBase>(value) || std::holds_alternative<pepp::bts::FrameObject>(value))
    return form == DW_FORM_exprloc;
  else if (std::holds_alternative<pepp::bts::SourceFile>(value)) return form == DW_FORM_udata;
  else if (std::holds_alternative<pepp::bts::SectionOffset>(value) ||
           std::holds_alternative<pepp::bts::RangeList>(value))
    return form == DW_FORM_sec_offset;
  else if (std::holds_alternative<pepp::bts::SectionedAddress>(value))
    return form == DW_FORM_addr || form == DW_FORM_exprloc;
  switch (form) {
  case DW_FORM_data1: [[fallthrough]];
  case DW_FORM_data2: [[fallthrough]];
  case DW_FORM_data4: [[fallthrough]];
  case DW_FORM_data8: [[fallthrough]];
  case DW_FORM_udata: [[fallthrough]];
  case DW_FORM_sdata: [[fallthrough]];
  case DW_FORM_flag: [[fallthrough]];
  case DW_FORM_flag_present: return true;
  default: return false;
  }
}
} // namespace

pepp::bts::DebugInfoTreeID pepp::bts::DebugInfoTree::append_child(DebugInfoTreeID parent, Tags tag) {
  const DebugInfoTreeID ret{static_cast<u32>(_entries.size())};
  _entries.push_back({.tag = tag, .parent = parent});
  _entries.at(parent.value).children.push_back(ret);
  return ret;
}

void pepp::bts::DebugInfoTree::append_attribute(DebugInfoTreeID entry, AttributeNames name, AttributeForms form,
                                                Value value) {
  if (!form_holds(form, value)) throw std::logic_error("DebugInfoTree: the form cannot hold the value");
  _entries.at(entry.value).attributes.push_back({{name, form}, std::move(value)});
}

pepp::bts::AbbreviationSet::AbbreviationSet(const DebugInfoTree &tree) : _abbreviation_indices(tree.size()) {
  for (DebugInfoTreeID id = tree.root(); id.value < tree.size(); id = DebugInfoTreeID{id.value + 1}) {
    const auto &entry = tree[id];
    Abbreviation abbreviation{.code = 0,
                              .tag = entry.tag,
                              .children = entry.children.empty() ? ChildrenDetermination::DW_CHILDREN_no
                                                                 : ChildrenDetermination::DW_CHILDREN_yes};
    for (const auto &attribute : entry.attributes) abbreviation.attributes.push_back(attribute.specification);
    const auto same = [&](const Abbreviation &other) {
      abbreviation.code = other.code;
      return other == abbreviation;
    };
    const auto it = std::ranges::find_if(_abbreviations, same);
    _abbreviation_indices[id.value] = static_cast<size_t>(it - _abbreviations.begin());
    if (it != _abbreviations.end()) continue;
    // Section 7.5.2 reserves code 0 for null entries.
    abbreviation.code = _abbreviations.size() + 1;
    _abbreviations.push_back(std::move(abbreviation));
  }
}
