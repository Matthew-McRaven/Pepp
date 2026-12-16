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
#include "core/compile/ssa/parser.hpp"
#include <bit>
#include <catch/catch.hpp>
#include <string>
#include <variant>
#include <vector>
#include "core/compile/ssa/parser_error.hpp"
#include "core/compile/ssa/printer.hpp"

namespace {
using namespace pepp::tc::ssa;
using NullaryError = ParserError::NullaryError;
using UnaryError = ParserError::UnaryError;

struct Parsed {
  Module module;
  pepp::tc::DiagnosticTable diag;
  std::vector<std::unique_ptr<Function>> functions;

  explicit Parsed(std::string_view text) : functions(parse(diag, module, text)) {}
};

std::string print(const Parsed &parsed, const Function &fn) {
  const pepp::tc::support::SourceFileTable sources;
  return to_string(fn, parsed.module, sources, pepp::tc::c::pep10());
}
} // namespace

TEST_CASE("IL reader", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  // A printed function reads back as itself. The text uses %later before defining it.
  const std::string text =
      R"(define internal @f(%c: s8, %n: i16, ...) -> f64 attributes {section = ".text.f", section_flags = "ax"} {
^start:
  jump ^loop(%c, Inf, -0, @g-4)

^loop(%i: i16, %x: f64, %y: f32, %z: i64):
  brif %i, ^loop(%later, -NaN:0x1, sNaN:0x1, @g+4), ^done

^done:
  jump ^exit(%i)

^exit(%later: i16):
  ret %x
}
)";
  const Parsed round_trip(text);
  REQUIRE(round_trip.diag.count() == 0);
  REQUIRE(round_trip.functions.size() == 1);
  const Function &fn = *round_trip.functions[0];
  CHECK(print(round_trip, fn) == text);

  // A literal argument takes the class of its parameter. A subnormal is in range.
  const Parsed numbers("define @g() -> f64 {\n^a:\n  jump ^b(1e-45, 5e-324)\n^b(%x: f32, %y: f64):\n  ret 2\n}\n");
  REQUIRE(numbers.diag.count() == 0);
  const Function &g = *numbers.functions.at(0);
  const auto con = [&](Ref ref) { return g.cons[ref.index].value; };
  const auto args = g.blocks[0]->jump.targets[0].args;
  CHECK(std::bit_cast<u32>(std::get<float>(con(args[0]))) == 1u);
  CHECK(std::bit_cast<u64>(std::get<double>(con(args[1]))) == 1u);
  CHECK(std::get<double>(con(g.blocks[1]->jump.arg)) == 2.0);

  // After an error, reading resumes at the next define.
  const Parsed resumed("define @bad() {\n^a:\n  nope\n}\ndefine common @good() {\n^a:\n  ret\n}\n");
  CHECK(resumed.diag.count() == 1);
  REQUIRE(resumed.functions.size() == 1);
  CHECK(resumed.functions[0]->linkage == Linkage::Common);
}

TEST_CASE("IL reader errors", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  struct Case {
    std::string_view text;
    std::string message;
    u32 row, column;
  };
  const auto nullary = [](NullaryError err) { return ParserError::to_string(err); };
  const auto unary = [](UnaryError err, std::string_view arg) { return ParserError::to_string(err, arg); };
  const std::vector<Case> cases{
      {"nope", unary(UnaryError::Token_Invalid, "Identifier(nope)"), 0, 0},
      {"target 5", nullary(NullaryError::Name_Expected), 0, 7},
      {"define f", nullary(NullaryError::Symbol_Expected), 0, 7},
      {"define @f(i32)", nullary(NullaryError::Value_Expected), 0, 10},
      {"define @f(%x i32)", unary(UnaryError::Token_Expected, ":"), 0, 13},
      {"define @f(%x: q8)", nullary(NullaryError::Type_Expected), 0, 14},
      {"define @f() attributes {align = 2}", unary(UnaryError::Attribute_Unknown, "align"), 0, 24},
      {"define @f() attributes {section = \"a\", section = \"b\"}", unary(UnaryError::Attribute_Repeated, "section"), 0,
       39},
      {"define @f() attributes {section = 2}", nullary(NullaryError::String_Expected), 0, 34},
      {"define @f() {\n}", nullary(NullaryError::Block_Expected), 1, 0},
      {"define @f() {\n^a:\n}", nullary(NullaryError::Terminator_Expected), 2, 0},
      {"define @f() {\n^a:\n  brif , ^a, ^a\n}", nullary(NullaryError::Operand_Expected), 2, 7},
      {"define @f() {\n^a:\n  ret @g+ 4\n}", nullary(NullaryError::Offset_Expected), 2, 10},
      {"define @f() {\n^a:\n  trap\n^b(%x: s8):\n  trap\n}", nullary(NullaryError::Class_Expected), 3, 7},
      {"define @f() -> f64 {\n^a:\n  ret 1e+999\n}", unary(UnaryError::Literal_OutOfRange, "1e+999"), 2, 6},
      {"define @f() {\n^a:\n  jump ^b(1e+999)\n^b(%x: f64):\n  trap\n}",
       unary(UnaryError::Literal_OutOfRange, "1e+999"), 2, 10},
      {"define @f() {\n^a:\n  jump ^b\n}", unary(UnaryError::Block_Undefined, "b"), 2, 7},
      {"define @f() {\n^a:\n  ret %x\n}", unary(UnaryError::Value_Undefined, "x"), 2, 6},
      {"define @f() {\n^a:\n  trap\n^a:\n  trap\n}", unary(UnaryError::Block_Redefined, "a"), 3, 0},
      {"define @f(%x: i32) {\n^a:\n  trap\n^b(%x: i64):\n  trap\n}", unary(UnaryError::Class_Mismatch, "x"), 3, 3},
  };
  for (const auto &[text, message, row, column] : cases) {
    INFO(text);
    const Parsed parsed(text);
    CHECK(parsed.functions.empty());
    REQUIRE(parsed.diag.count() == 1);
    const auto &[where, diagnostic] = *parsed.diag.cbegin();
    CHECK(diagnostic.message == message);
    CHECK(where.span.lower().row == row);
    CHECK(where.span.lower().column == column);
  }
}
