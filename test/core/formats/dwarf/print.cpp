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

#include "core/formats/dwarf/print.hpp"
#include <catch.hpp>
#include <string>
#include <vector>

using namespace pepp::bts;

TEST_CASE("DWARF values print as in GNU readelf", "[scope:core][scope:core.formats][kind:unit][arch:*]") {
  using enum AttributeForms;
  using enum AttributeNames;
  using enum Operations;
  constexpr u8 address_size = 2;
  constexpr size_t unit_offset = 0x40;
  const auto text = [](AttributeNames name, AttributeForms form, const FormValue &value) {
    return attribute_string<ElfEndian::be>({.name = name, .form = form, .value = value}, unit_offset, address_size);
  };
  CHECK(text(DW_AT_name, DW_FORM_string, {.string = "x"}) == "x");
  CHECK(text(DW_AT_low_pc, DW_FORM_addr, {.number = 0}) == "0");
  CHECK(text(DW_AT_low_pc, DW_FORM_addr, {.number = 0x1F}) == "0x1f");
  CHECK(text(DW_AT_const_value, DW_FORM_udata, {.number = 300}) == "300");
  CHECK(text(DW_AT_const_value, DW_FORM_sdata, {.number = static_cast<u64>(-5)}) == "-5");
  CHECK(text(DW_AT_type, DW_FORM_ref4, {.number = 0xC}) == "<0x4c>");
  CHECK(text(DW_AT_const_value, DW_FORM_data16, {}) == "<DW_FORM_data16>");
  CHECK(text(DW_AT_language, DW_FORM_data2, {.number = bits::to_underlying(Languages::DW_LANG_C11)}) == "29\t(C11)");
  CHECK(text(DW_AT_language, DW_FORM_data2, {.number = 0x33}) == "51\t(unknown: 0x33)");
  const u64 encoding = bits::to_underlying(BaseTypeEncodings::DW_ATE_signed_char);
  CHECK(text(DW_AT_encoding, DW_FORM_data1, {.number = encoding}) == "6\t(signed char)");
  CHECK(to_string(Languages::DW_LANG_hi_user) == "implementation defined: 0xffff");
  CHECK(to_string(Tags{0x77}) == "Unknown TAG value: 0x77");
  CHECK(to_string(Tags::DW_TAG_hi_user) == "User TAG value: 0xffff");
  CHECK(to_string(AttributeNames{0x2345}) == "Unknown AT value: 2345");
  CHECK(to_string(AttributeForms{0x77}) == "Unknown FORM value: 77");

  const auto op = [](Operations o) { return bits::to_underlying(o); };
  const std::vector<u8> location{op(DW_OP_addr), 0x01, 0x02, op(DW_OP_stack_value)};
  CHECK(text(DW_AT_const_value, DW_FORM_block, {.block = location}) == "4 byte block: 3 1 2 9f ");
  CHECK(text(DW_AT_location, DW_FORM_exprloc, {.block = location}) ==
        "4 byte block: 3 1 2 9f \t(DW_OP_addr: 102; DW_OP_stack_value)");

  const auto expression = [](const std::vector<u8> &bytes) {
    return expression_string<ElfEndian::be>(bytes, address_size);
  };
  CHECK(expression({op(DW_OP_fbreg), 0x7C, op(DW_OP_bregx), 0x03, 0x04}) == "DW_OP_fbreg: -4; DW_OP_bregx: 3 4");
  CHECK(expression({op(DW_OP_lit31), op(DW_OP_const2s), 0xFF, 0xFF}) == "DW_OP_lit31; DW_OP_const2s: -1");
  CHECK(expression({op(DW_OP_nop), op(DW_OP_const2u), 0x01}) == "DW_OP_nop; <unexpected end of data>");
}
