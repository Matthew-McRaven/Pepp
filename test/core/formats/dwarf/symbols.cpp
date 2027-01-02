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

#include "core/formats/dwarf/symbols.hpp"
#include <catch.hpp>
#include <initializer_list>
#include <string_view>
#include <vector>

using namespace pepp::bts;

TEST_CASE("DWARF symbols per compilation unit", "[scope:core][scope:core.formats][kind:unit][arch:*]") {
  using enum Tags;
  using enum AttributeNames;
  using enum AttributeForms;
  using enum ChildrenDetermination;
  constexpr u8 address_size = 2;
  const std::vector<Abbreviation> abbreviations{
      {1, DW_TAG_compile_unit, DW_CHILDREN_yes, {{DW_AT_name, DW_FORM_string}}},
      {2, DW_TAG_label, DW_CHILDREN_no, {{DW_AT_name, DW_FORM_string}, {DW_AT_low_pc, DW_FORM_addr}}},
      {3, DW_TAG_variable, DW_CHILDREN_no,
       {{DW_AT_name, DW_FORM_string}, {DW_AT_location, DW_FORM_exprloc}, {DW_AT_decl_line, DW_FORM_udata}}},
      {4, DW_TAG_constant, DW_CHILDREN_no,
       {{DW_AT_name, DW_FORM_string}, {DW_AT_const_value, DW_FORM_udata}, {DW_AT_external, DW_FORM_flag}}},
      {5, DW_TAG_lexical_block, DW_CHILDREN_yes, {}},
      {6, DW_TAG_label, DW_CHILDREN_no,
       {{DW_AT_name, DW_FORM_string}, {DW_AT_low_pc, DW_FORM_addr}, {DW_AT_declaration, DW_FORM_flag_present}}},
      {7, DW_TAG_structure_type, DW_CHILDREN_no,
       {{DW_AT_name, DW_FORM_string}, {DW_AT_declaration, DW_FORM_flag_present}}},
      {8, DW_TAG_subprogram, DW_CHILDREN_no,
       {{DW_AT_name, DW_FORM_string}, {DW_AT_low_pc, DW_FORM_addr}, {DW_AT_high_pc, DW_FORM_udata}}},
      {9, DW_TAG_subprogram, DW_CHILDREN_no,
       {{DW_AT_name, DW_FORM_string}, {DW_AT_low_pc, DW_FORM_addr}, {DW_AT_high_pc, DW_FORM_addr}}},
  };
  const auto op = [](Operations o) { return bits::to_underlying(o); };
  const std::vector<u8> address_location{op(Operations::DW_OP_addr), 0x03, 0x04};
  const std::vector<u8> implicit{op(Operations::DW_OP_lit0), op(Operations::DW_OP_stack_value)};
  const std::vector<u8> frame_offset{op(Operations::DW_OP_fbreg), 0x7C};
  // Append a childless entry to parent.
  const auto entry = [](auto &parent, const Abbreviation &abbreviation, std::initializer_list<FormValue> values) {
    auto child = parent.child(abbreviation);
    for (const auto &value : values) child.value(value);
  };
  BlockStorage abbrev, info;
  write_abbreviations(abbrev, abbreviations);
  {
    CompileUnitWriter<ElfEndian::be> unit(info, abbreviations[0], address_size, 0);
    unit.value({.string = "os.pep"});
    entry(unit, abbreviations[1], {{.string = "main"}, {.number = 0x0102}});
    entry(unit, abbreviations[2], {{.string = "buffer"}, {.block = address_location}, {.number = 7}});
    // read_symbols omits a variable without a fixed address.
    entry(unit, abbreviations[2], {{.string = "implicit"}, {.block = implicit}, {.number = 8}});
    entry(unit, abbreviations[2], {{.string = "local"}, {.block = frame_offset}, {.number = 9}});
    entry(unit, abbreviations[3], {{.string = "DECI"}, {.number = 0xFFFC}, {.number = 1}});
    {
      // read_symbols flattens nested scopes into the unit's list.
      auto block = unit.child(abbreviations[4]);
      entry(block, abbreviations[1], {{.string = "inner"}, {.number = 0x0506}});
    }
    // Has an address, yet appears in declarations and not symbols.
    entry(unit, abbreviations[5], {{.string = "declared"}, {.number = 0x0708}});
    // An incomplete type declares no symbol.
    entry(unit, abbreviations[6], {{.string = "S"}});
    entry(unit, abbreviations[7], {{.string = "f"}, {.number = 0x090A}, {.number = 6}});
    entry(unit, abbreviations[8], {{.string = "g"}, {.number = 0x0910}, {.number = 0x0918}});
  }
  {
    CompileUnitWriter<ElfEndian::be> unit(info, abbreviations[0], address_size, 0);
    unit.value({.string = "user.pep"});
  }

  const auto units = read_symbols<ElfEndian::be>(info.get(0, info.size()), abbrev.get(0, abbrev.size()));
  REQUIRE(units.has_value());
  REQUIRE(units->size() == 2);
  CHECK((*units)[0].name == "os.pep");
  CHECK((*units)[1].name == "user.pep");
  CHECK((*units)[1].symbols.empty());
  CHECK((*units)[0].declarations == std::vector<std::string_view>{"declared"});
  CHECK((*units)[0].symbols == std::vector<DebugSymbol>{
                                   {.name = "main", .tag = DW_TAG_label, .value = 0x0102},
                                   {.name = "buffer", .tag = DW_TAG_variable, .value = 0x0304, .line = 7},
                                   {.name = "DECI", .tag = DW_TAG_constant, .value = 0xFFFC, .external = true},
                                   {.name = "inner", .tag = DW_TAG_label, .value = 0x0506},
                                   {.name = "f", .tag = DW_TAG_subprogram, .value = 0x090A, .size = 6},
                                   {.name = "g", .tag = DW_TAG_subprogram, .value = 0x0910, .size = 8},
                               });
}
