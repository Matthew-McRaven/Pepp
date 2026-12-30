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
#include <map>
#include <string>
#include <variant>
#include <vector>
#include "asmb_parser.hpp"
#include "assemble.hpp"
#include "core/formats/elf/packed_access_symbol.hpp"
#include "core/langs/asmb/object_code_error.hpp"
#include "core/math/bitmanip/strings.hpp"

namespace {
using namespace pepp::tc;
using pepp::tc::asmb::ObjectCodeError;

// Returns the st_size of each named symbol.
template <pepp::bts::ElfBits B, pepp::bts::ElfEndian E>
std::map<std::string, u64> symbol_sizes(const pepp::bts::PackedElf<B, E> &elf) {
  const pepp::bts::PackedSymbolReader<B, E> reader(elf, pepp::bts::find_named_section(elf, ".symtab"));
  std::map<std::string, u64> ret;
  for (const auto &symbol : reader)
    if (const auto name = bits::until_nul(reader.get_symbol_name(symbol)); !name.empty())
      ret.emplace(name, static_cast<u64>(symbol.st_size));
  return ret;
}

std::map<std::string, u64> symbol_sizes(DriverResult result) {
  REQUIRE(result.diagnostics.count() == 0);
  return std::visit([](const auto &file) { return symbol_sizes(*file); }, result.elf()->elf);
}
} // namespace

TEST_CASE("Symbol sizes from .SIZE", "[scope:core][scope:core.langs][kind:int][arch:*]") {
  using asmb_test::assemble;
  // The last .SIZE of a symbol wins, and .SIZE may precede the definition.
  CHECK(symbol_sizes(assemble("k: .EQUATE 6\n.SIZE f, 1\n.SIZE y, k\nf: ASLA\nASLA\n.SIZE f, .-f\ny: .WORD 1\n.WORD 2\n"
                              "z: .BLOCK 1\n.SIZE z, y - f + 1\n")) ==
        std::map<std::string, u64>{{"f", 2}, {"k", 2}, {"y", 6}, {"z", 3}});
  // The 16-bit location counter of the Pep assembler wraps to 0 at the end of a full section.
  CHECK(symbol_sizes(assemble("a: .BLOCK 1\nf: .BLOCK 65535\n.SIZE f, .-f\n")) ==
        std::map<std::string, u64>{{"a", 1}, {"f", 65535}});
  CHECK(symbol_sizes(assemble("f: .BLOCK 65535\n.BLOCK 1\n.SIZE f, .-f\n")) ==
        std::map<std::string, u64>{{"f", 65536}});
  // Without .SIZE, a code label has size 0 and a data label has the size of its line. f is a tail of leaf.
  CHECK(symbol_sizes(assemble("f: ASLA\nASLA\nleaf: .WORD 1\n.WORD 2\n")) ==
        std::map<std::string, u64>{{"f", 0}, {"leaf", 2}});
  // GCC ends a function with ".-f", and Clang with a ".Lfunc_end" label.
  CHECK(symbol_sizes(assemble<RISCVDriverOptions>("f: nop\nnop\n.size f, .-f\ng: nop\n.Lfunc_end1:\n"
                                                  ".size g, .Lfunc_end1-g\n.bss\nb: .zero 8\n.size b, 8\n")) ==
        std::map<std::string, u64>{{"b", 8}, {"f", 8}, {"g", 4}});

  using enum ObjectCodeError::UnaryError;
  const auto [size, message] = GENERATE(table<const char *, std::string>({
      {"nothing, 1", ObjectCodeError::to_string(Size_UndefinedSymbol, "nothing")},
      {"f, f", ObjectCodeError::to_string(Size_NotConstant, "f")},
      {"f, .-nothing", ObjectCodeError::to_string(Size_NotConstant, "f")},
      {"f, d-f", ObjectCodeError::to_string(Size_NotConstant, "f")}, // d is in another section.
      {"f, -1", ObjectCodeError::to_string(Argument_ValueDoesNotFit, "unsigned 32 bits")},
      {"f, f-.", ObjectCodeError::to_string(Argument_ValueDoesNotFit, "unsigned 32 bits")},
  }));
  CAPTURE(size);
  const std::string source = std::string("f: ASLA\n.SIZE ") + size + "\n.SECTION \".data\", \"rw\"\nd: .BYTE 1\n";
  CHECK(asmb_test::diagnostics_in(assemble(source).diagnostics) == std::vector<std::string>{"2: " + message});
}
