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
#include <filesystem>
#include <map>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>
#include "./helpers.hpp"
#include "core/compile/diagnostic/diagnostic_table.hpp"
#include "core/langs/ldscript/parser.hpp"
#include "core/link/linker_passes.hpp"

namespace {
using namespace link_test;
// The value, size and output section name of a symbol.
using Placement = std::tuple<u32, u32, std::string>;

LinkContext link_commons(std::string_view commands, Symbols a, Symbols b) {
  write_bytes("common_a.o", bytes_of(a));
  write_bytes("common_b.o", bytes_of(b));
  pepp::tc::DiagnosticTable diag;
  auto script = pepp::tc::ldscript::parse(diag, "SECTIONS { .text 0x10 : { *(.text) } " + std::string(commands) + " }");
  REQUIRE(diag.count() == 0);
  LinkOptions options;
  options.inputs.push_back({LinkInput::Script{std::move(script)}});
  options.inputs.push_back({std::filesystem::path("common_a.o")});
  options.inputs.push_back({std::filesystem::path("common_b.o")});
  return do_link(std::move(options));
}

// Returns each symbol's placement. The two files declare buffer with different sizes and alignments.
std::map<std::string, Placement> placements(std::string_view commands) {
  const auto result = link_commons(commands,
                                   {{.name = "small", .common = true, .size = 2, .value = 2},
                                    {.name = "buffer", .common = true, .size = 4, .value = 4}},
                                   {{.name = "buffer", .common = true, .size = 8, .value = 2}});
  CHECK(result.diagnostics.count(Severity::Error) == 0);
  const auto elf = reread<ElfBits::b32, ElfEndian::le>(result);
  const PackedSymbolReader<ElfBits::b32, ElfEndian::le> symtab(elf, find_named_section(elf, ".symtab"));
  std::map<std::string, Placement> ret;
  for (const std::string name : {"small", "buffer"}) {
    const auto symbol = symtab.get_symbol(symtab.find_symbol(name));
    REQUIRE(symbol.st_shndx < elf.section_headers.size());
    CHECK(elf.section_headers[symbol.st_shndx].sh_type == bits::to_underlying(SectionTypes::SHT_NOBITS));
    ret[name] = {symbol.st_value, symbol.st_size, std::string(section_name(elf, symbol.st_shndx))};
  }
  return ret;
}
} // namespace

TEST_CASE("Common symbols are allocated", "[scope:core][scope:core.link][kind:int][arch:*][!throws]") {
  using Placements = std::map<std::string, Placement>;
  // buffer takes its size from the second file and its alignment from the first.
  const Placements in_bss{{"small", {0x100, 2, ".bss"}}, {"buffer", {0x104, 8, ".bss"}}};
  CHECK(placements(".bss 0x100 : { *(.bss) *(COMMON) }") == in_bss);
  CHECK(placements(".bss 0x100 : { *(.bss) }") == in_bss);
  CHECK(placements(".first 0x80 : { common_b.o(COMMON) } .bss 0x100 : { *(.bss) }") ==
        Placements{{"small", {0x100, 2, ".bss"}}, {"buffer", {0x80, 8, ".first"}}});

  const auto tls =
      link_commons("", {{.name = "tls", .type = SymbolType::STT_TLS, .common = true, .size = 4, .value = 4}}, {});
  CHECK(entries_of(tls.diagnostics) ==
        std::vector<Diagnostic>{{Severity::Error, SymbolCode::TlsCommon, InputElfSymbolHandle{ElfFileID{1}, 1}}});
}
