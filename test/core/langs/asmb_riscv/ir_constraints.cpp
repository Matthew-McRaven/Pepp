/*
 * Copyright (c) 2026. Stanley Warford, Matthew McRaven
 *  This program is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, either version 3 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */
#include <optional>
#include <tuple>
#include <utility>
#include <vector>
#include "asmb_parser.hpp"
#include "assemble.hpp"
#include "core/compile/diagnostic/diagnostic_table.hpp"
#include "core/langs/asmb/object_code_error.hpp"
#include "core/langs/asmb_riscv/object_code.hpp"
#include "core/langs/asmb_riscv/parser.hpp"

namespace {
using asmb_test::assemble;
using pepp::tc::asmb::ArgumentConstraint;
using enum pepp::tc::expr::Signedness;
} // namespace

TEST_CASE("Argument constraints of RISC-V lines", "[scope:core][scope:core.langs][kind:unit][arch:*]") {
  pepp::tc::asmb::Context ctx;
  const auto lines = asmb_test::parse<pepp::tc::asmb_riscv::Parser>(
      ctx, ".byte 1\n.half 1\n.word 1\naddi x1, x1, 1\nsw x1, 0(x2)\n"
           "slli x1, x1, 1\nlui x1, 1\nbeq x1, x2, 0\njal x1, 0\nadd x1, x2, x3");
  REQUIRE(lines.size() == 10);
  const std::vector<std::optional<ArgumentConstraint>> expected{
      ArgumentConstraint{8, Bits},
      ArgumentConstraint{16, Bits},
      ArgumentConstraint{32, Bits},
      ArgumentConstraint{12, Signed},
      ArgumentConstraint{12, Signed},
      ArgumentConstraint{5, Unsigned},
      ArgumentConstraint{20, Unsigned},
      ArgumentConstraint{13, Signed, 2},
      ArgumentConstraint{21, Signed, 2},
      std::nullopt};
  for (std::size_t it = 0; it < lines.size(); it++) {
    CAPTURE(it);
    CHECK(pepp::tc::asmb_riscv::argument_constraint(*lines[it]) == expected[it]);
  }
}

TEST_CASE("RISC-V data arguments are validated while generating object code",
          "[scope:core][scope:core.langs][kind:unit][arch:*]") {
  using E = pepp::tc::asmb::ObjectCodeError;
  for (const char *source : {".byte 255", ".byte -128", ".byte 3 - 4", ".half 0xFFFF", ".word -1", "l: .word l",
                             ".word undefined",
                             ".equ t, -1\n.byte t\naddi x1, x0, t\n.equ c, 1 == 1\n.byte c\naddi x1, x0, c"}) {
    CAPTURE(source);
    CHECK(assemble<pepp::tc::RISCVDriverOptions>(source).ok());
  }

  using UE = E::UnaryError;
  for (const auto &[source, error, bits] : std::vector<std::tuple<const char *, UE, const char *>>{
           {".byte 256", UE::Argument_ValueDoesNotFit, "8 bits"},
           {".byte 255 + 1", UE::Argument_ValueDoesNotFit, "8 bits"},
           {".byte k\nk: .equ 300", UE::Argument_ValueDoesNotFit, "8 bits"},
           // A hexadecimal equate stays unsigned.
           {".equ u, 0xFFFFFFFF\n.byte u", UE::Argument_ValueDoesNotFit, "8 bits"},
           {".half 0x10000", UE::Argument_ValueDoesNotFit, "16 bits"},
           {"l: .half l", UE::Argument_AddressDoesNotFit, "16 bits"},
           {".byte undefined", UE::Argument_AddressDoesNotFit, "8 bits"},
       }) {
    CAPTURE(source);
    const auto result = assemble<pepp::tc::RISCVDriverOptions>(source);
    REQUIRE(result.diagnostics.count() == 1);
    CHECK(result.diagnostics.cbegin()->second.message == E::to_string(error, bits));
  }
}

TEST_CASE("RISC-V instruction arguments are validated while generating object code",
          "[scope:core][scope:core.langs][kind:unit][arch:*]") {
  using E = pepp::tc::asmb::ObjectCodeError;
  // An undefined target is only known once linked.
  for (const char *source : {"addi x1, x1, 2047", "addi x1, x1, -2048", "slli x1, x1, 31", "lui x1, 0xFFFFF",
                             "lui x1, %hi(0x12345678)", "l: beq x1, x2, l", "jal x1, undefined",
                             "l: auipc x1, %pcrel_hi(l)", "andi x2, x2, ~15", ".equ m, ~15\nandi x2, x2, m"}) {
    CAPTURE(source);
    CHECK(assemble<pepp::tc::RISCVDriverOptions>(source).ok());
  }

  using UE = E::UnaryError;
  for (const auto &[source, error, bits] : std::vector<std::tuple<const char *, UE, const char *>>{
           {"addi x1, x1, 2048", UE::Argument_ValueDoesNotFit, "signed 12 bits"},
           {"slli x1, x1, 32", UE::Argument_ValueDoesNotFit, "unsigned 5 bits"},
           {"lui x1, 0x100000", UE::Argument_ValueDoesNotFit, "unsigned 20 bits"},
           {"beq x1, x2, 4096", UE::Argument_ValueDoesNotFit, "signed 13 bits"},
           {"l: addi x1, x1, l", UE::Argument_AddressDoesNotFit, "signed 12 bits"},
       }) {
    CAPTURE(source);
    const auto result = assemble<pepp::tc::RISCVDriverOptions>(source);
    REQUIRE(result.diagnostics.count() == 1);
    CHECK(result.diagnostics.cbegin()->second.message == E::to_string(error, bits));
  }
  const auto odd = assemble<pepp::tc::RISCVDriverOptions>("beq x1, x2, 3");
  REQUIRE(odd.diagnostics.count() == 1);
  CHECK(odd.diagnostics.cbegin()->second.message == E::to_string(E::NullaryError::Argument_OddOffset));
}
