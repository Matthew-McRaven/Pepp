/*
 * Copyright (c) 2023-2026 J. Stanley Warford, Matthew McRaven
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
#include <catch/catch.hpp>
#include "core/arch/pepx/uarch/pep10.hpp"
#include "core/langs/ucode/pep_parser.hpp"
#include "core/langs/ucode/pep_str.hpp"

namespace {
using pep::uarch::Signal;
using pep::ucode::Line;
} // namespace

TEST_CASE("Microassemble against a datapath description", "[scope:core][scope:core.langs][kind:unit][arch:pep10]") {
  const auto &one_byte = pep::pep10::one_byte_datapath;
  const auto &two_byte = pep::pep10::two_byte_datapath;

  SECTION("Formatter normalizes code lines") {
    // The formatter normalizes spacing, case, signal order, and skipped groups.
    const auto program =
        pep::ucode::parse("C  =    2, a\t= 1, MemRead;sck,nCk\n//comment\n\nLoadCk\nC=31;CCk//done", one_byte);
    CHECK(program.errors.empty());
    REQUIRE(program.lines.size() == 5);
    CHECK(program.lines[0].controls.get(Signal::A) == 1);
    CHECK(program.lines[0].controls.is_enabled(Signal::MemRead));
    CHECK_FALSE(program.lines[1].address.has_value());
    CHECK(program.lines[4].address == 2);
    CHECK(pep::ucode::microcode(program).size() == 3);
    CHECK(pep::ucode::format(program, one_byte, pep::ucode::FormatStyle::Listing) ==
          "1. MemRead, A=1, C=2; NCk, SCk\n//comment\n\n2. LoadCk\n3. C=31; CCk//done\n");
  }

  SECTION("Formatter normalizes tests") {
    const auto program = pep::ucode::parse("UnitPre: IR=0x123456, Mem[0x1]=0xFE, s=1\nUnitPost: X=5, Mem[0x10]=0x102",
                                           one_byte);
    CHECK(program.errors.empty());
    REQUIRE(program.lines.size() == 2);
    CHECK(program.lines[0].type == Line::Type::Pre);
    const auto tests = pep::ucode::collect_tests(program);
    CHECK(tests.pre.size() == 3);
    CHECK(tests.post.size() == 2);
    CHECK(pep::ucode::format(program, one_byte) ==
          "UnitPre: IR=0x123456, Mem[0x0001]=0xFE, S=1\nUnitPost: X=0x0005, Mem[0x0010]=0x0102\n");
  }

  SECTION("Signals outside the datapath are rejected") {
    CHECK(pep::ucode::parse("MDROCk", one_byte).errors.size() == 1);
    CHECK(pep::ucode::parse("MDRCk", two_byte).errors.size() == 1);
    CHECK(pep::ucode::parse("MDROCk, MDRECk", two_byte).errors.empty());
  }

  SECTION("Errors report the 0-based source line") {
    const auto program = pep::ucode::parse("A=1\nMemRead, MemWrite\n", one_byte);
    REQUIRE(program.errors.size() == 1);
    CHECK(program.errors[0].line == 1);
  }

  SECTION("Malformed lines produce one error each") {
    const auto source = GENERATE(as<std::string>{},
                                 "C=3;C=3",                    // Duplicate signal
                                 "C=1;CCk=1",                  // Clock with a value
                                 "AMux=2",                     // Exceeds 1 bit
                                 "C=32",                       // Exceeds 5 bits
                                 "x:C=0",                      // Symbol declaration
                                 "C=x",                        // Symbolic value
                                 "C=0;CCk;",                   // Trailing semicolon
                                 "C=0 A=1",                    // Missing comma
                                 "cat=1",                      // Unknown signal
                                 "C=,A=5",                     // Missing value
                                 "MemRead, MemWrite",          // Both memory signals
                                 "UnitPost: X=5 Mem[0x1]=27",  // Missing comma
                                 "UnitPost: X 5",              // Missing =
                                 "UnitPost: X=X",              // Missing number
                                 "UnitPost: Mem[0x10000]=0",   // Address out of range
                                 "UnitPost: Mem[0xFFFF]=0x10000", // Value out of range
                                 "UnitPost: T1=0x100",         // Exceeds 1-byte register
                                 "UnitPost: IR=0x1000000",     // Exceeds 3-byte register
                                 "UnitPost: S=2");             // Exceeds status bit
    const auto program = pep::ucode::parse(source, one_byte);
    CHECK(program.errors.size() == 1);
    CHECK(program.lines.empty());
  }
}
