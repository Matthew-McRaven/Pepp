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
#include <catch.hpp>
#include <memory>
#include <string_view>
#include <type_traits>
#include <variant>
#include <vector>
#include "core/driver/executable.hpp"
#include "core/formats/dwarf/symbols.hpp"
#include "core/formats/elf/packed_access_symbol.hpp"
#include "core/formats/elf/packed_ops.hpp"
#include "core/langs/asmb/debug_macro.hpp"
#include "core/link/link_options.hpp"

TEST_CASE("Assembler symbols in .debug_info", "[scope:core][scope:core.langs][kind:int][arch:pep10]") {
  using namespace pepp::tc;
  using namespace pepp::bts;
  const auto source = R"(.MACRO pop1
ADDSP 1,i
.ENDM
.SECTION "text","rx"
main:LDWA count,d
sub:pop1
.SECTION "data","rw"
count:.WORD 3
K:.EQUATE 5
G:.EQUATE 0xFFFC
.EXPORT G
)";
  ExecutableSpec spec;
  spec.sources.push_back(
      AssemblySource{"symbols.pep", Pep10DriverOptions{.macros = std::make_shared<MacroTable>()}, {}, source});
  spec.link.inputs.push_back({pepp::link::LinkInput::Script{pepp::link::pep_user_script()}});
  auto result = assemble_and_link(std::move(spec));
  REQUIRE(result.ok());

  auto f = [](const auto &file) {
    using File = std::remove_cvref_t<decltype(*file)>;
    const auto units = read_symbols(*file);
    REQUIRE(units.has_value());
    // No listing was requested, so only one unit in CU entry.
    REQUIRE(units->size() == 1);
    CHECK((*units)[0].name == "symbols.pep");
    // The link relocated addresses, while constants need no relocation.
    const PackedSymbolReader<File::elf_bits, File::elf_endian> symtab(*file, find_named_section(*file, ".symtab"));
    const auto address_of = [&](std::string_view name) {
      return u64(symtab.get_symbol(symtab.find_symbol(name)).st_value);
    };
    using enum Tags;
    // A label on a macro invocation (i.e., sub) still gets one entry.
    const std::vector<DebugSymbol> expected{
        {.name = "main", .tag = DW_TAG_label, .value = address_of("main"), .line = 5},
        {.name = "sub", .tag = DW_TAG_label, .value = address_of("sub"), .line = 6},
        {.name = "count", .tag = DW_TAG_variable, .value = address_of("count"), .line = 8},
        {.name = "K", .tag = DW_TAG_constant, .value = 5, .line = 9},
        {.name = "G", .tag = DW_TAG_constant, .value = 0xFFFC, .external = true, .line = 10},
    };
    CHECK((*units)[0].symbols == expected);
  };
  std::visit(f, result.open());
}

TEST_CASE("Line markers place debug symbols and macros", "[scope:core][scope:core.langs][kind:int][arch:pep10]") {
  using namespace pepp::tc;
  using namespace pepp::bts;
  auto result = assemble_pep10(Pep10DriverOptions{}, {}, "# 7 \"b.inc\"\n.MACRO m\n.ENDM\nx:ASLA\n");
  REQUIRE(result.elf() != nullptr);
  const auto check = [](const auto &file) {
    const auto info = section_bytes(*file, find_named_section(*file, ".debug_info"));
    const auto abbrev = section_bytes(*file, find_named_section(*file, ".debug_abbrev"));
    const CompileUnitReader<ElfEndian::be> units(info, abbrev);
    const auto unit = units.unit(0).value();
    // x's entry follows the unit's own.
    const auto x = std::ranges::next(unit.begin())->value();
    CHECK(x.find(AttributeNames::DW_AT_decl_file)->number == 2);
    CHECK(x.find(AttributeNames::DW_AT_decl_line)->number == 9);
    CHECK(asmb::read_macros(*file).value().at(0).line == 7);
  };
  std::visit(check, to_input_elf(*result.elf()));
}
