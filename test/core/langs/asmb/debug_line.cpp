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
#include <fmt/format.h>
#include <fmt/ranges.h>
#include <iterator>
#include <string>
#include <vector>
#include "assemble.hpp"
#include "core/formats/elf/packed_access_symbol.hpp"
#include "core/formats/elf/packed_ops.hpp"
#include "core/langs/asmb/debug/line.hpp"
#include "core/langs/asmb/debug/macro.hpp"

namespace {
// Returns the rows of each table of the default source, as "address: file:line" (e.g., "0: 1:1, 4: 2:9").
std::vector<std::string> format_tables(pepp::tc::DriverResult result) {
  std::vector<std::string> ret;
  for (const auto &table : asmb_test::line_tables(result, pepp::tc::asmb::debugLineSourceFile)) {
    std::vector<std::string> rows;
    for (const auto &row : table) rows.push_back(fmt::format("{}: {}:{}", row.start, row.file, row.line));
    ret.push_back(fmt::format("{}", fmt::join(rows, ", ")));
  }
  return ret;
}
} // namespace

TEST_CASE("ET_REL and .debug_line", "[scope:core][scope:core.langs][kind:unit][arch:*]") {
  using namespace pepp::bts;
  using namespace pepp::tc;
  // As in an ET_REL, both sections start at 0. Rows of separate sections share offsets.
  PackedGrowableElfLE32 elf(ElfFileType::ET_REL, ElfMachineType::EM_RISCV, ElfABI::ELFOSABI_NONE);
  ensure_section_header_table(elf);
  const auto text = add_named_section(elf, ".text", SectionTypes::SHT_PROGBITS);
  const auto data = add_named_section(elf, ".data", SectionTypes::SHT_PROGBITS);
  const auto symtab = add_named_symtab(elf, ".symtab", add_named_section(elf, ".strtab", SectionTypes::SHT_STRTAB));
  {
    PackedSymbolWriter<ElfBits::b32, ElfEndian::le> symbols(elf, symtab);
    for (const auto section : {text, data}) {
      PackedElfSymbol<ElfBits::b32, ElfEndian::le> symbol;
      symbol.st_shndx = section;
      symbol.set_type(SymbolType::STT_SECTION);
      symbols.add_symbol(std::move(symbol));
    }
  }
  const auto line = add_named_section(elf, asmb::debugLineSection, SectionTypes::SHT_PROGBITS);
  LineProgramWriter<ElfEndian::le> writer(*elf.section_data[line],
                                          pepp::tc::asmb::detail::debug_line_header(4, ".", asmb::debugLineSourceFile));
  writer.row(0x0, 4, 1, 1);
  writer.end_sequence();
  writer.row(0x0, 4, 1, 5);
  writer.finish();
  // A second unit with the same file name, as when two objects assembled from stdin are linked.
  LineProgramWriter<ElfEndian::le> second(*elf.section_data[line],
                                          pepp::tc::asmb::detail::debug_line_header(4, ".", asmb::debugLineSourceFile));
  second.row(0x0, 4, 1, 9);
  second.finish();
  const auto &operands = writer.address_operands();
  REQUIRE(operands.size() == 2);
  REQUIRE(second.address_operands().size() == 1);
  pepp::tc::asmb::detail::write_section_relocations<ElfBits::b32, ElfEndian::le>(
      elf, line, asmb::debugLineSection,
      {{operands[0].offset, text, 0, bits::to_underlying(RelocationsRISCV::R_RISCV_32)},
       {operands[1].offset, data, 0, bits::to_underlying(RelocationsRISCV::R_RISCV_32)},
       {second.address_operands()[0].offset, text, 0, bits::to_underlying(RelocationsRISCV::R_RISCV_32)}});

  // text and data are at the same address, but are both kept because they have different sections.
  const auto tables = read_line_tables(elf);
  REQUIRE(tables.has_value());
  REQUIRE(tables->count(asmb::debugLineSourceFile) == 2);
  const auto first_rows = tables->find(asmb::debugLineSourceFile)->second.rows();
  CHECK(std::vector<LineRow>(first_rows.begin(), first_rows.end()) ==
        std::vector<LineRow>{{1, text, 0, 4}, {5, data, 0, 4}});
  // The units are not merged, and keep their section order.
  const auto second_rows = std::next(tables->find(asmb::debugLineSourceFile))->second.rows();
  CHECK(std::vector<LineRow>(second_rows.begin(), second_rows.end()) == std::vector<LineRow>{{9, text, 0, 4}});
}

TEST_CASE("Line tables of an assembly file", "[scope:core][scope:core.langs][kind:int][arch:*]") {
  using namespace pepp::tc;
  using asmb_test::assemble;
  // Like GNU as, omit instructions before the first .loc, and keep a macro's .loc in effect after its expansion.
  const char *pep = "ASLA\n.FILE 1 \"a.c\"\n.FILE 2 \"a.h\"\n.LOC 1 5\nASLA\nASLA\n.LOC 2 9\nASLA\n"
                    ".MACRO m\nASLA\n.LOC 1 7\nASLA\n.ENDM\nm\nASLA\n.SECTION \".data\", \"rw\"\n.BYTE 1\n";
  CHECK(format_tables(assemble(pep)) ==
        std::vector<std::string>{"1: 2:5, 2: 2:5, 3: 3:9, 4: 3:9, 5: 2:7, 6: 2:7, 0: 1:17",
                                 "0: 1:1, 1: 1:5, 2: 1:6, 3: 1:8, 4: 1:14, 5: 1:14, 6: 1:15, 0: 1:17"});
  const char *riscv = "nop\n.file 1 \"a.c\"\n.loc 1 5\nnop\n";
  CHECK(format_tables(assemble<RISCVDriverOptions>(riscv)) == std::vector<std::string>{"4: 2:5", "0: 1:1, 4: 1:4"});

  CHECK(format_tables(assemble("ASLA\n")) == std::vector<std::string>{"0: 1:1"});
  const char *marked = "# 7 \"a.S\"\nASLA\n";
  CHECK(format_tables(assemble(marked)) == std::vector<std::string>{"0: 2:7", "0: 1:2"});
  // A # not followed by a number and a name starts a comment in a RISC-V program.
  CHECK(format_tables(assemble<RISCVDriverOptions>("# 7 \"a.S\" 2\nnop\n# 3\nnop\n")) ==
        std::vector<std::string>{"0: 2:7, 4: 2:9", "0: 1:2, 4: 1:4"});
  const Pep10DriverOptions preprocessed{.debug_files = {.origin = asmb::AssemblyOrigin::Preprocessor}};
  CHECK(format_tables(assemble_pep10(preprocessed, {}, marked)) == std::vector<std::string>{"0: 2:7"});
}

TEST_CASE("Listing file names", "[scope:core][scope:core.langs][kind:unit][arch:*]") {
  using namespace pepp::tc;
  const asmb::DebugLineFiles named{.source = "src/prog.pep", .listing = "out/prog.lst"};
  // Only the Assembler listing takes files.listing as-is, so that every kind gets its own line table.
  CHECK(listing_file(named, asmb::ListingKind::Assembler, ".pepl") == "out/prog.lst");
  CHECK(listing_file(named, asmb::ListingKind::Hex, ".peph") == "out/prog.peph");
  CHECK(listing_file({.source = "src/prog.pep"}, asmb::ListingKind::Assembler, ".pepl") == "src/prog.pepl");
  CHECK(listing_file({}, asmb::ListingKind::Binary, ".pepb") == "source.pepb");
}

TEST_CASE("Macro define strings keep default values", "[scope:core][scope:core.langs][kind:unit][arch:*]") {
  using namespace pepp::tc;
  const MacroDefinition macro{
      "m", {{.name = "a"}, {.name = "b", .default_value = "0"}, {.name = "c", .default_value = ""}}, ".WORD \\a"};
  const auto string = asmb::detail::define_string(macro);
  CHECK(string == "m(a,b=0,c=) .WORD \\a");
  const auto parsed = asmb::detail::parse_define_string(string);
  REQUIRE(parsed.has_value());
  const auto &parameters = (*parsed)->parameters;
  REQUIRE(parameters.size() == 3);
  CHECK(parameters[0].name == "a");
  CHECK(!parameters[0].default_value.has_value());
  CHECK(parameters[1].name == "b");
  CHECK(parameters[1].default_value == "0");
  // An empty default is still a default.
  CHECK(parameters[2].name == "c");
  CHECK(parameters[2].default_value == "");
  CHECK((*parsed)->body == ".WORD \\a");
}
