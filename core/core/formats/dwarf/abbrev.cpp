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

#include "core/formats/dwarf/abbrev.hpp"
#include <stdexcept>

size_t pepp::bts::write_abbreviations(AStorage &out, bits::span<const Abbreviation> abbreviations) {
  const auto ret = out.size();
  for (const auto &[code, tag, children, attributes] : abbreviations) {
    // Section 7.5.2: code 0 is reserved for null entries.
    if (code == 0) throw std::logic_error("write_abbreviations: abbreviation code 0 is reserved");
    out.append_uleb(code);
    out.append_uleb(bits::to_underlying(tag));
    out.append(bits::to_underlying(children));
    for (const auto &[name, form] : attributes) {
      if (form == AttributeForms::DW_FORM_implicit_const)
        throw std::logic_error("write_abbreviations: DW_FORM_implicit_const is not supported");
      out.append_uleb(bits::to_underlying(name));
      out.append_uleb(bits::to_underlying(form));
    }
    out.append_uleb(0);
    out.append_uleb(0);
  }
  out.append_uleb(0);
  return ret;
}

std::expected<std::vector<pepp::bts::Abbreviation>, std::string>
pepp::bts::parse_abbreviations(bits::span<const u8> abbrev, size_t offset) {
  if (offset > abbrev.size()) return std::unexpected("abbreviations offset is past the end of .debug_abbrev");
  ByteCursor c{abbrev.subspan(offset)};
  return parse_abbreviations(c);
}

std::expected<std::vector<pepp::bts::Abbreviation>, std::string> pepp::bts::parse_abbreviations(ByteCursor &c) {
  std::vector<Abbreviation> ret;
  for (u64 code = c.uleb(); c.ok() && code != 0; code = c.uleb()) {
    auto &abbreviation = ret.emplace_back(Abbreviation{.code = code, .tag = Tags(c.uleb())});
    abbreviation.children = ChildrenDetermination(c.fixed<u8>());
    // Section 7.5.3: each declaration's specifications end with a 0, 0 pair.
    for (u64 name = c.uleb(), form = c.uleb(); c.ok() && (name != 0 || form != 0); name = c.uleb(), form = c.uleb()) {
      if (AttributeForms(form) == AttributeForms::DW_FORM_implicit_const)
        return std::unexpected("DW_FORM_implicit_const is not supported");
      abbreviation.attributes.push_back({AttributeNames(name), AttributeForms(form)});
    }
  }
  if (!c.ok()) return std::unexpected(c.error);
  return ret;
}
