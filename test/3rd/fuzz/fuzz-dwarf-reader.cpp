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
// FuzzTest's <elf.h> macros replace enumerators in these headers, so include them first.
#include "core/formats/byte_cursor.hpp"
#include "core/formats/dwarf/abbrev.hpp"
#include "core/formats/dwarf/die_cu.hpp"
#include "core/formats/dwarf/die_tree.hpp"
#include "core/formats/dwarf/print.hpp"
#include "core/formats/dwarf/symbols.hpp"
#include "core/formats/elf/packed_storage.hpp"

#include <fuzztest/fuzztest.h>
#include <gtest/gtest.h>
#include <string>
#include <tuple>
#include "fuzz-asm.hpp"

namespace {
using namespace pepp::bts;
using Bytes = ::bits::span<const u8>;

Bytes bytes_of(const std::string &text) { return {reinterpret_cast<const u8 *>(text.data()), text.size()}; }

// Each read_* function returns the first error, or an empty string.
std::string read_abbreviation_tables(Bytes abbrev) {
  for (ByteCursor c{abbrev}; c.remaining() > 0;)
    if (const auto table = parse_abbreviations(c); !table) return table.error();
  return {};
}

template <ElfEndian E> std::string read_entries(const DebugInfoEntryReader<E> &unit, size_t unit_offset) {
  u32 next_max_depth = 0;
  for (const auto &entry : unit) {
    if (!entry) return entry.error();
    EXPECT_LE(entry->depth, next_max_depth);
    next_max_depth = entry->depth + (entry->has_children ? 1 : 0);
    for (const auto &attribute : entry->attributes) attribute_string<E>(attribute, unit_offset, unit.address_size());
  }
  return {};
}

template <ElfEndian E> std::string read_units(Bytes info, Bytes abbrev) {
  const CompileUnitReader<E> units(info, abbrev);
  for (size_t offset = 0; offset < info.size();) {
    const auto unit = units.unit(offset);
    if (!unit) return unit.error();
    else if (const auto error = read_entries(*unit, offset); !error.empty()) return error;
    offset = unit->end_offset();
  }
  const auto symbols = read_symbols<E>(info, abbrev);
  return symbols ? std::string{} : symbols.error();
}

// The readers must not throw or crash on any bytes.
void ReadsAnySections(const std::string &info_text, const std::string &abbrev_text) {
  const auto info = bytes_of(info_text), abbrev = bytes_of(abbrev_text);
  fuzz_asm::print_input(".debug_info: " + block_string(info) + "\n.debug_abbrev: " + block_string(abbrev));
  read_abbreviation_tables(abbrev);
  read_units<ElfEndian::le>(info, abbrev);
  read_units<ElfEndian::be>(info, abbrev);
}

// Returns a .debug_info and .debug_abbrev to mutate, since random bytes rarely form a unit.
template <ElfEndian E> std::tuple<std::string, std::string> valid_sections() {
  using enum Tags;
  using enum AttributeNames;
  using enum AttributeForms;
  DebugInfoTree tree;
  tree.append_attribute(tree.root(), DW_AT_name, DW_FORM_string, "a.c");
  tree.append_attribute(tree.root(), DW_AT_stmt_list, DW_FORM_sec_offset, SectionOffset{".debug_line", 0});
  const auto type = tree.append_child(tree.root(), DW_TAG_base_type);
  tree.append_attribute(type, DW_AT_encoding, DW_FORM_data1, u64{5});
  const auto function = tree.append_child(tree.root(), DW_TAG_subprogram);
  tree.append_attribute(function, DW_AT_name, DW_FORM_string, "f");
  tree.append_attribute(function, DW_AT_low_pc, DW_FORM_addr, SymbolAddress{"f"});
  tree.append_attribute(function, DW_AT_high_pc, DW_FORM_data4, u64{8});
  const auto object = tree.append_child(function, DW_TAG_variable);
  tree.append_attribute(object, DW_AT_name, DW_FORM_string, "x");
  tree.append_attribute(object, DW_AT_decl_line, DW_FORM_udata, u64{3});
  tree.append_flag(object, DW_AT_external);
  tree.append_attribute(object, DW_AT_type, DW_FORM_ref4, type);
  tree.append_attribute(object, DW_AT_location, DW_FORM_exprloc, SymbolAddress{"x"});

  const AbbreviationSet abbreviations(tree);
  BlockStorage info, abbrev;
  const auto table = static_cast<u32>(write_abbreviations(abbrev, abbreviations.abbreviations()));
  write_compile_unit<E>(info, tree, abbreviations, 4, table);
  const auto info_bytes = info.get(0, info.size()), abbrev_bytes = abbrev.get(0, abbrev.size());
  return {{info_bytes.begin(), info_bytes.end()}, {abbrev_bytes.begin(), abbrev_bytes.end()}};
}
} // namespace

// Readers stop at the first error, so each seed must read with no error.
TEST(DwarfReaderSeeds, ReadWithoutErrors) {
  const auto [le_info, le_abbrev] = valid_sections<ElfEndian::le>();
  EXPECT_EQ(read_abbreviation_tables(bytes_of(le_abbrev)), "");
  EXPECT_EQ(read_units<ElfEndian::le>(bytes_of(le_info), bytes_of(le_abbrev)), "");
  const auto [be_info, be_abbrev] = valid_sections<ElfEndian::be>();
  EXPECT_EQ(read_units<ElfEndian::be>(bytes_of(be_info), bytes_of(be_abbrev)), "");
}

FUZZ_TEST(DwarfReader, ReadsAnySections)
    .WithDomains(fuzztest::Arbitrary<std::string>().WithMaxSize(4096),
                 fuzztest::Arbitrary<std::string>().WithMaxSize(1024))
    .WithSeeds({valid_sections<ElfEndian::le>(), valid_sections<ElfEndian::be>()});
