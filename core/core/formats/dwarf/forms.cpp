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

#include "core/formats/dwarf/forms.hpp"

size_t pepp::bts::form_size(AttributeForms form, const FormValue &value) {
  using enum AttributeForms;
  switch (form) {
  case DW_FORM_string: return value.string.size() + 1;
  case DW_FORM_data1: [[fallthrough]];
  case DW_FORM_flag: return 1;
  case DW_FORM_data2: return 2;
  case DW_FORM_data4: return 4;
  case DW_FORM_data8: return 8;
  case DW_FORM_udata: return bits::getULEB128Size(value.number);
  case DW_FORM_sdata: return bits::getSLEB128Size(static_cast<i64>(value.number));
  case DW_FORM_flag_present: return 0;
  case DW_FORM_sec_offset: return 4;
  case DW_FORM_ref4: return 4;
  case DW_FORM_block: [[fallthrough]];
  case DW_FORM_exprloc: return bits::getULEB128Size(value.block.size()) + value.block.size();
  default: throw std::logic_error("form_size: unsupported attribute form");
  }
}
std::expected<size_t, std::string> pepp::bts::detail::unit_size(u32 unit_length, size_t available) {
  // Section 7.2.2 reserves 0xfffffff0 through 0xffffffff. Section 7.4 item 1 uses 0xffffffff for a 64-bit length.
  if (unit_length == 0xffffffff) return std::unexpected("64-bit DWARF is not supported");
  else if (unit_length >= 0xfffffff0) return std::unexpected("reserved unit_length value");
  const size_t ret = sizeof(u32) + unit_length;
  if (ret > available) return std::unexpected("unit_length extends past the end of the section");
  return ret;
}
