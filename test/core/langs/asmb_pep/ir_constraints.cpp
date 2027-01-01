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
#include <utility>
#include <vector>
#include "asmb_parser.hpp"
#include "assemble.hpp"
#include "core/compile/diagnostic/diagnostic_table.hpp"
#include "core/compile/macro/macro_table.hpp"
#include "core/langs/asmb/object_code_error.hpp"
#include "core/langs/asmb_pep/object_code.hpp"
#include "core/langs/asmb_pep/parser.hpp"

namespace {
using asmb_test::assemble;
using pepp::tc::asmb::ArgumentConstraint;
using enum pepp::tc::expr::Signedness;
} // namespace

TEST_CASE("Argument constraints of Pep/10 lines", "[scope:core][scope:core.langs][kind:unit][arch:*]") {
  pepp::tc::asmb::Context ctx;
  const auto lines =
      asmb_test::parse<pepp::tc::asmb_pep::Parser>(ctx, ".BYTE 1\n.WORD 1\nLDWA 1,i\nASLA\n.ASCII \"a\"");
  REQUIRE(lines.size() == 5);
  const std::vector<std::optional<ArgumentConstraint>> expected{
      ArgumentConstraint{8, Bits},
      ArgumentConstraint{16, Bits},
      ArgumentConstraint{16, Bits},
      std::nullopt,
      std::nullopt};
  for (std::size_t it = 0; it < lines.size(); it++) {
    CAPTURE(it);
    CHECK(pepp::tc::asmb_pep::argument_constraint(*lines[it]) == expected[it]);
  }
}

TEST_CASE("Pep/10 arguments are validated while generating object code",
          "[scope:core][scope:core.langs][kind:unit][arch:*]") {
  using E = pepp::tc::asmb::ObjectCodeError;
  for (const char *source : {".BYTE 255", ".BYTE -128", ".WORD 0xFFFF", ".WORD -1", "LDWA 0xFFFF,i", "l: .BYTE l",
                             "t: .EQUATE -1\nu: .EQUATE t\n.BYTE t\n.BYTE u"}) {
    CAPTURE(source);
    CHECK(assemble(source).ok());
  }

  // Value of k is not known when .byte is parsed, which demonstrates why we check constraints while generating object
  // code.
  for (const auto &[source, bits] :
       std::vector<std::pair<const char *, const char *>>{{".BYTE 256", "8 bits"},
                                                          {".BYTE -129", "8 bits"},
                                                          {".BYTE ~0", "8 bits"},
                                                          {".BYTE k\nk: .EQUATE 300", "8 bits"},
                                                          // 65535 needs 17 signed bits, so u stays unsigned.
                                                          {"u: .EQUATE 0x10000 + -1\n.BYTE u", "8 bits"},
                                                          {".WORD 70000", "16 bits"},
                                                          {"LDWA 0x10000,i", "16 bits"}}) {
    CAPTURE(source);
    const auto result = assemble(source);
    REQUIRE(result.diagnostics.count() == 1);
    CHECK(result.diagnostics.cbegin()->second.message == E::to_string(E::UnaryError::Argument_ValueDoesNotFit, bits));
    CHECK(result.diagnostics.cbegin()->second.severity == pepp::tc::Severity::Error);
  }

  CHECK(assemble(".INPUT port").ok()); // Another file can define the port.
  const auto local_port = assemble(".INPUT .Lport\n.Lport: .BLOCK 1");
  REQUIRE(local_port.diagnostics.count() == 1);
  CHECK(local_port.diagnostics.cbegin()->second.message == E::to_string(E::UnaryError::Port_LocalLabel, ".Lport"));
}

TEST_CASE("Pep/10 warns on non-immediate ADD/SUBSP", "[scope:core][scope:core.langs][kind:unit][arch:pep10]") {
  using pepp::tc::Severity;
  for (const char *source : {"ADDSP 2,d", "SUBSP 2,s"}) {
    CAPTURE(source);
    const auto result = assemble(source);
    CHECK(result.ok());
    REQUIRE(result.diagnostics.count() == 1);
    CHECK(result.diagnostics.cbegin()->second.severity == Severity::Warning);
  }
}

TEST_CASE("Pep/10 object code errors still produce a listing", "[scope:core][scope:core.langs][kind:int][arch:pep10]") {
  using E = pepp::tc::asmb::ObjectCodeError;
  const auto source = "LDWA 1,i\n.BYTE 256\nRET\n";
  const pepp::tc::FormattingOptions formatting{.listings = {pepp::tc::asmb::ListingKind::Assembler}};
  auto result = assemble(source, formatting);
  REQUIRE(result.diagnostics.count() == 1);
  CHECK(result.diagnostics.cbegin()->second.message == E::to_string(E::UnaryError::Argument_ValueDoesNotFit, "8 bits"));
  CHECK(result.diagnostics.cbegin()->second.severity == pepp::tc::Severity::Error);
  CHECK_FALSE(result.ok());
  CHECK(result.elf() == nullptr);
  CHECK(result.unchecked_elf() != nullptr);
  const auto formatted = result.listing();
  REQUIRE(formatted.has_value());
  const auto &listing = *formatted;
  // The bad value is zeroed and later lines keep their addresses.
  REQUIRE(listing.size() >= 3);
  CHECK(listing[0].starts_with("0000 "));
  CHECK(listing[1].starts_with("0003  00 "));
  CHECK(listing[2].starts_with("0004  01 "));
}
