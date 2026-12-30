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
#include "core/langs/tac/parser.hpp"
#include <bit>
#include <catch/catch.hpp>
#include <string>
#include <utility>
#include <variant>
#include <vector>
#include "core/compile/ir_tac/tac_counters.hpp"
#include "core/compile/ir_tac/verifier.hpp"
#include "core/langs/tac/parser_error.hpp"
#include "core/langs/tac/printer.hpp"

namespace {
using namespace pepp::tc::tac;

struct Parsed {
  Module module;
  pepp::tc::support::SourceFileTable sources;
  pepp::tc::DiagnosticTable diag;

  explicit Parsed(std::string_view text) { parse(diag, module, sources, text); }
};

// Checks that the text prints back as itself. It must hold exactly one function.
void check_round_trip(std::string_view text) {
  const Parsed parsed(text);
  REQUIRE(parsed.diag.count() == 0);
  REQUIRE(parsed.module.functions.size() == 1);
  CHECK(to_string(*parsed.module.functions[0], parsed.module, parsed.sources) == text);
}

constexpr std::string_view rv32_module = R"(target rv32

declare @puts(i32) -> i32
declare @printf(i32, ...) -> i32

define @f(%p: i32) -> i32 {
^start:
  %v = load @g {volatile, loc = ["\xc2\xa0.c", 1, 1]} : (i32) -> i32
  store %v, %p : (i32, i32) -> ()
  store.i16 %v, %p : (i32, i32) -> ()
  %r = call @puts(@g) : (i32) -> i32
  switch %r, ^done(%v), [1: ^done(%r), -5: ^done(%v), 7: ^bad] {loc = ["s.c", 2, 3]}

^bad:
  trap

^done(%x: i32):
  ret %x
}

define internal @g() {
^start:
  ret {loc = ["s.c", 9, 1]}
}
)";
} // namespace

TEST_CASE("IL parser", "[scope:core][scope:core.langs][kind:unit][arch:*]") {
  // A printed function reads back as itself. The text uses %later before defining it.
  check_round_trip(
      R"(define available_externally @f(%c: s8, %n: i16, ...) -> f64 {
^start:
  jump ^loop(%c, Inf, -0, @g-4)

^loop(%i: i16, %x: f64, %y: f32, %z: i64):
  brif %i, ^loop(%later, -NaN:0x1, sNaN:0x1, @g+4), ^done

^done:
  jump ^exit(%i)

^exit(%later: i16):
  ret %x
}
)");

  // The example of grammar.md, with a narrowing conversion, two calls without results and a nop.
  check_round_trip(
      R"(define internal @f(%c: s8, ...) -> i16 attributes {noinline, section = ".text.f", section_flags = "rx"} {
^start:
  %x = alloc 8 {align = 2, loc = ["f.c", 3, 5]} : (i16) -> i16
  %x.1 = load.s8 %x : (i16) -> i16
  %less = cmp.slt %x.1, undef : (i16, i16) -> i16
  %0 = copy 0.1 : (f64) -> f64
  %1 = trunc %0 : (f64) -> f32
  store -3, @a+2 : (i16, i16) -> ()
  blit %x, @a {size = 12} : (i16, i16) -> ()
  %r = call @"g-1"(%c, 2) : (s8, ..., i16) -> i16
  call %r() : () -> ()
  call @""() : () -> s16
  nop : () -> ()
  jump ^loop(%r)

^loop(%i: i16):
  brif %less, ^loop(%i), ^done

^done:
  ret %r
}
)");

  // A literal argument takes the class of its parameter. A subnormal is in range.
  const Parsed numbers("define @g() -> f64 {\n^a:\n  jump ^b(1e-45, 5e-324)\n^b(%x: f32, %y: f64):\n  ret 2\n}\n");
  REQUIRE(numbers.diag.count() == 0);
  const Function &g = *numbers.module.functions.at(0);
  const auto con = [&](Ref ref) { return g.cons[ref.index].value; };
  const auto args = g.blocks[0]->terminator.successors[0].args;
  CHECK(std::bit_cast<u32>(std::get<float>(con(args[0]))) == 1u);
  CHECK(std::bit_cast<u64>(std::get<double>(con(args[1]))) == 1u);
  CHECK(std::get<double>(con(g.blocks[1]->terminator.arg)) == 2.0);

  // A module prints back as itself. For rv32, a symbol operand has the class i32.
  Parsed unit(rv32_module);
  REQUIRE(unit.diag.count() == 0);
  CHECK(to_string(unit.module, unit.sources) == rv32_module);
  CHECK_FALSE(to_string(unit.module, unit.sources, {.debug_info = false}).contains("loc"));

  // The printer omits the target if the layout has no target name.
  unit.module.subtarget.layout.name = {};
  CHECK(to_string(unit.module, unit.sources).starts_with("declare @puts"));

  // Data definitions, with explicit padding and a forward reference to @s.
  const std::string_view globals = R"(target pep10

@tab = internal constant <{ i16 3, i16 -1, i16 65535, i16 @s }> {align = 2, section = ".rodata"}
@s = constant <{ i8 -128, [1 x i8] zeroinitializer, i16 @tab+2, f32 -0, f64 -Inf, [4 x i8] c"a\x00\xff\"" }>
@t = common global <{ i32 undef }> {thread_local}
)";
  const Parsed data(globals);
  REQUIRE(data.diag.count() == 0);
  CHECK(to_string(data.module, data.sources) == globals);

  // Aggregate types. The size of !v includes its tail padding.
  const std::string_view types = R"(target pep10

!pair = { i8, i32 }
!v = { [3 x !pair], f64, i8 } {align = 16}
)";
  const Parsed aggregates(types);
  REQUIRE(aggregates.diag.count() == 0);
  CHECK(to_string(aggregates.module, aggregates.sources) == types);
  CHECK(aggregates.module.types.at(1).layout.size == 6);
  CHECK(aggregates.module.types.at(2).layout.size == 32);
  const Parsed rv32_pair("target rv32\n!pair = { i8, i32 }\n");
  CHECK(rv32_pair.module.types.at(1).layout.size == 8);

  // Aggregate arguments and results have the signless integer type as wide as a pointer.
  const std::string_view by_value = R"(target pep10

!pair = { i8, i32 }

declare @take(i16 {byval = !pair}) -> !pair

define @give(%q: i16 {byval = !pair}) -> !pair {
^start:
  %r = call @take(%q) : (i16 {byval = !pair}) -> !pair
  ret %r
}
)";
  const Parsed passed(by_value);
  REQUIRE(passed.diag.count() == 0);
  CHECK(to_string(passed.module, passed.sources) == by_value);
  CHECK(passed.module.functions.at(0)->signature.result.type == DataType{Encoding::Bits, 16});
}

TEST_CASE("IL parser reads the machine forms", "[scope:core][scope:core.langs][kind:unit][arch:rv]") {
  const std::string_view text = R"(target rv32
form machine_ssa

define @f(i32, i32) -> i32 attributes {stack = [[8, 4], [1, 1]]} {
^start:
  %p = copy $a0 : (i32) -> i32
  %x = load %p-4 : (i32) -> i32
  store %x, $stack.0+4 : (i32, i32) -> ()
  store.i8 $zero, $stack.1 : (i32, i32) -> ()
  store $a1, $sp+2048 : (i32, i32) -> ()
  $a0 = copy $stack.0 : (i32) -> i32
  call @f($a0, $a1) : (i32, i32) -> i32
  brif cmp.slt %x, $zero : (i32, i32), ^loop(%x), ^done

^loop(%i: i32):
  brif %i, ^loop(%i), ^done

^done:
  ret $a0
}
)";
  const Parsed machine(text);
  REQUIRE(machine.diag.count() == 0);
  CHECK(to_string(machine.module, machine.sources) == text);
  // %p, %x and %i, but no register.
  CHECK(count_tac(*machine.module.functions[0], machine.module)[std::to_underlying(TACCounter::Tmps)] == 3);

  // The printer writes the ABI name of a register given by its architectural name.
  const Parsed renamed("target rv32\nform no_vregs\ndefine @f() {\n^a:\n  $x10 = copy $x8 : (i32) -> i32\n  ret\n}\n");
  REQUIRE(renamed.diag.count() == 0);
  CHECK(to_string(renamed.module, renamed.sources).contains("  $a0 = copy $s0 :"));
}

TEST_CASE("IL parser resumes after errors", "[scope:core][scope:core.langs][kind:unit][arch:*][!throws]") {
  // After an error, reading resumes at the next define or declare.
  const Parsed resumed("define @bad() {\n^a:\n  nope\n}\ndefine common @good() {\n^a:\n  ret\n}\n");
  CHECK(resumed.diag.count() == 1);
  REQUIRE(resumed.module.functions.size() == 1);
  CHECK(resumed.module.functions[0]->linkage == Linkage::Common);

  // A later parse() rejects a symbol already declared or defined in the Module.
  Parsed unit(rv32_module);
  parse(unit.diag, unit.module, unit.sources, "declare @f()");
  CHECK(unit.diag.count() == 1);
  CHECK(unit.module.declarations.size() == 2);

  // After an error, the parser skips symbol operands and resumes at the next data definition.
  const Parsed recovered("@a = global <{ i8 256, i16 @b }>\n!t = { i8 }\n@b = global <{ i16 @a }>\n");
  CHECK(recovered.diag.count() == 1);
  CHECK(recovered.module.types.size() == 2);
  CHECK(recovered.module.data.size() == 1);
}

TEST_CASE("IL parser errors", "[scope:core][scope:core.langs][kind:unit][arch:*][!throws]") {
  struct Case {
    std::string_view text;
    std::string message;
    u32 row, column;
  };
  const auto nullary = [](NullaryError err) { return to_string(err); };
  const auto unary = [](UnaryError err, std::string_view arg) { return to_string(err, arg); };
  const std::vector<Case> cases{
      {"nope", unary(UnaryError::Token_Invalid, "Identifier(nope)"), 0, 0},
      {"@a = global <{ i8 256 }>", unary(UnaryError::Literal_OutOfRange, "256"), 0, 18},
      {"@a = global <{ i8 -129 }>", unary(UnaryError::Literal_OutOfRange, "-129"), 0, 18},
      {"@a = global <{ i9 0 }>", nullary(NullaryError::Type_Expected), 0, 15},
      {"@a = global <{ [3 x i8] c\"ab\" }>", unary(UnaryError::Length_Mismatch, "3"), 0, 16},
      {"@a = global <{ i8 0 }> {volatile = 1}", unary(UnaryError::Attribute_Unknown, "volatile"), 0, 24},
      {"@a = global <{ i8 %x }>", nullary(NullaryError::Constant_Expected), 0, 18},
      {"!a = { !b }", unary(UnaryError::Type_Unknown, "b"), 0, 7},
      {"declare @f(i16 {byval = !p})", unary(UnaryError::Type_Unknown, "p"), 0, 24},
      {"!p = { i8 }\ndeclare @f(i32 {byval = !p})", to_string(VerifierErrorCode::Aggregate_Mismatch, "i32"), 1, 11},
      {"declare @f(i16 {align = 2})", unary(UnaryError::Attribute_Unknown, "align"), 0, 16},
      {"declare @f(i16 {byval = 2})", nullary(NullaryError::Aggregate_Expected), 0, 24},
      {"!a = { s8 }", nullary(NullaryError::FieldType_Expected), 0, 7},
      {"!a = { i8 }\n!a = { i8 }", unary(UnaryError::Type_Redefined, "a"), 1, 0},
      {"!a = { [2 x [3 x i8]] }", nullary(NullaryError::Type_Expected), 0, 12},
      {"!a = { [4294967296 x i8] }", unary(UnaryError::Literal_OutOfRange, "4294967296"), 0, 8},
      {"!a = { [4294967295 x i32] }", nullary(NullaryError::Type_TooLarge), 0, 0},
      {"target 5", nullary(NullaryError::Name_Expected), 0, 7},
      {"define f", nullary(NullaryError::Symbol_Expected), 0, 7},
      {"define @f(i32)", nullary(NullaryError::Value_Expected), 0, 10},
      {"define @f(%x i32)", unary(UnaryError::Token_Expected, ":"), 0, 13},
      {"define @f(%x: q8)", nullary(NullaryError::Type_Expected), 0, 14},
      {"define @f() attributes {align = 2}", unary(UnaryError::Attribute_Unknown, "align"), 0, 24},
      {"define @f() attributes {section = \"a\", section = \"b\"}", unary(UnaryError::Attribute_Duplicate, "section"),
       0, 39},
      {"define @f() attributes {section = 2}", nullary(NullaryError::String_Expected), 0, 34},
      {"define @f() attributes {section_flags = \"r\"}", to_string(VerifierErrorCode::Section_Invalid, "r"), 0, 23},
      {"@a = global <{ i8 0 }> {section = \"a\", section_flags = \"aw\"}",
       to_string(VerifierErrorCode::Section_Invalid, "aw"), 0, 23},
      {"define @f() {\n}", nullary(NullaryError::Block_Expected), 1, 0},
      {"define @f() {\n^a:\n}", nullary(NullaryError::Terminator_Expected), 2, 0},
      {"define @f() {\n^a:\n  brif , ^a, ^a\n}", nullary(NullaryError::Operand_Expected), 2, 7},
      {"define @f() {\n^a:\n  ret @g+ 4\n}", nullary(NullaryError::Offset_Expected), 2, 10},
      {"define @f() {\n^a:\n  trap\n^b(%x: s16):\n  trap\n}", nullary(NullaryError::Class_Expected), 3, 7},
      {"define @f() -> f64 {\n^a:\n  ret 1e+999\n}", unary(UnaryError::Literal_OutOfRange, "1e+999"), 2, 6},
      {"define @f() {\n^a:\n  jump ^b(1e+999)\n^b(%x: f64):\n  trap\n}",
       unary(UnaryError::Literal_OutOfRange, "1e+999"), 2, 10},
      {"define @f() {\n^a:\n  jump ^b\n}", unary(UnaryError::Block_Undefined, "b"), 2, 7},
      {"define @f() {\n^a:\n  ret %x\n}", to_string(VerifierErrorCode::Value_Undefined, "x"), 2, 6},
      {"define @f() {\n^a:\n  trap\n^a:\n  trap\n}", unary(UnaryError::Block_Redefined, "a"), 3, 0},
      {"define @f(%x: i32) {\n^a:\n  trap\n^b(%x: i64):\n  trap\n}", to_string(VerifierErrorCode::Class_Mismatch, "x"),
       3, 3},
      {"define @f() {\n^a:\n  %x = 5\n}", nullary(NullaryError::Operation_Expected), 2, 7},
      {"define @f() {\n^a:\n  frob 1\n}", unary(UnaryError::Operation_Unknown, "frob"), 2, 2},
      {"define @f() {\n^a:\n  %x = add.s8 1, 2 : (i16, i16) -> i16\n}", unary(UnaryError::Suffix_Invalid, "add.s8"), 2,
       7},
      {"define @f() {\n^a:\n  %x = load.s3 1 : (i16) -> i16\n}", unary(UnaryError::Suffix_Invalid, "load.s3"), 2, 7},
      {"define @f() {\n^a:\n  %x = add 1 : (i16) -> i16\n}", to_string(VerifierErrorCode::Operand_Count, "add"), 2, 7},
      {"define @f() {\n^a:\n  %x = add 1, 2 : (i16) -> i16\n}", nullary(NullaryError::Type_Count), 2, 7},
      {"define @f() {\n^a:\n  add 1, 2 : (i16, i16) -> i16\n}", nullary(NullaryError::Result_Mismatch), 2, 27},
      {"define @f() {\n^a:\n  %x = add 1, 2 : (i16, i32) -> i16\n}", unary(UnaryError::Operand_Class, "2"), 2, 14},
      {"define @f() {\n^a:\n  %x = alloc 8 : (i16) -> i16\n}", nullary(NullaryError::Alignment_Expected), 2, 7},
      {"define @f() {\n^a:\n  blit 1, 2 : (i16, i16) -> ()\n}", nullary(NullaryError::Size_Expected), 2, 2},
      {"define @f() {\n^a:\n  %x = add 1, 2 {volatile} : (i16, i16) -> i16\n}",
       unary(UnaryError::Attribute_Unknown, "volatile"), 2, 17},
      {"define @f() {\n^a:\n  %x = copy 1 {loc = [\"a.c\", 0, 1]} : (i16) -> i16\n}",
       nullary(NullaryError::LineColumn_Expected), 2, 29},
      {"define @f() {\n^a:\n  %y = copy %x : (i32) -> i32\n  %x = copy 1 : (i16) -> i16\n}",
       to_string(VerifierErrorCode::Class_Mismatch, "x"), 3, 2},
      {"define @f() {\n^a:\n  %x = add 1.5, 2 : (i16, i16) -> i16\n}", unary(UnaryError::Operand_Class, "1.5"), 2, 11},
      {"define @f() {\n^a:\n  call -0.0() : () -> ()\n}", unary(UnaryError::Operand_Class, "-0.0"), 2, 7},
      {"define @f() {\n^a:\ntarget rv32", nullary(NullaryError::Terminator_Expected), 2, 0},
      {"target z80", unary(UnaryError::Target_Unknown, "z80"), 0, 7},
      {"declare @f()\ntarget rv32", nullary(NullaryError::Target_Misplaced), 1, 0},
      {"target rv32\ntarget rv32", nullary(NullaryError::Target_Misplaced), 1, 0},
      {"declare @f()\ndefine @f() {\n^a:\n  ret\n}", to_string(VerifierErrorCode::Symbol_Redefined, "f"), 1, 7},
      {"declare @f()\nform ssa", nullary(NullaryError::Form_Misplaced), 1, 0},
      {"form ssa\nform ssa", nullary(NullaryError::Form_Misplaced), 1, 0},
      {"define @f() {\n^a:\n  $a0 = copy 1 : (i16) -> i16\n  ret\n}", unary(UnaryError::DollarId_Unknown, "a0"), 2, 2},
      {"target rv32\nform no_vregs\ndefine @f() {\n^a:\n  $a0 = copy $stack.0 : (i32) -> i32\n  ret\n}",
       unary(UnaryError::DollarId_Unknown, "stack.0"), 4, 13},
      {"define @f() attributes {stack = [[-1, 1]]}", nullary(NullaryError::SlotBytes_Expected), 0, 34},
      {"target rv32\ndefine @f() {\n^a:\n  %x = load $sp+4 : (i32) -> i32\n  ret\n}",
       to_string(VerifierErrorCode::MachineOperand_Unexpected), 3, 2},
      {"target rv32\nform no_vregs\ndefine @f() {\n^a:\n  %x = copy 1 : (i32) -> i32\n  ret\n}",
       to_string(VerifierErrorCode::Temporary_Unexpected, "x"), 4, 2},
      {"form non_ssa", unary(UnaryError::Form_Unknown, "non_ssa"), 0, 5},
      // The parser reports each verifier error at its label, instruction, terminator or data item.
      {"form non_strict_ssa\ndefine @f() {\n^a:\n"
       "  %x = copy 1 : (i16) -> i16\n  %x = copy 2 : (i16) -> i16\n  ret\n}",
       to_string(VerifierErrorCode::Definition_Duplicate, "x"), 4, 2},
      {"define @f() {\n^a:\n  %x = rem 1.0, 2.0 : (f64, f64) -> f64\n  ret\n}",
       to_string(VerifierErrorCode::Operation_Invalid, "rem"), 2, 2},
      {"define @f() {\n^a:\n  %x = load.s16 undef : (i16) -> i16\n  ret\n}",
       to_string(VerifierErrorCode::Operation_Invalid, "load"), 2, 2},
      {"define @f() {\n^a:\n  %x = copy 1 : (i16) -> i16\n  %y = itof.s8 %x : (i16) -> f32\n  ret\n}",
       to_string(VerifierErrorCode::Operation_Invalid, "itof"), 3, 2},
      {"define @f() {\n^a:\n  %x = store undef, undef : (i16, i16) -> i16\n  ret\n}",
       to_string(VerifierErrorCode::Result_Count, "store"), 2, 2},
      {"define @f() {\n^a:\n  %x = copy 1 : (i32) -> i32\n  %y = add %x, 2 : (i32, i16) -> i16\n  ret\n}",
       to_string(VerifierErrorCode::Operand_Mismatch, "x"), 3, 2},
      {"define @f() {\n^a:\n  %x = copy 1 : (i32) -> i32\n  jump ^b(%x)\n^b(%y: i16):\n  trap\n}",
       to_string(VerifierErrorCode::Argument_Mismatch, "x"), 3, 2},
      {"define @f() -> i16 {\n^a:\n  %x = copy 1 : (i32) -> i32\n  ret %x\n}",
       to_string(VerifierErrorCode::ReturnValue_Mismatch, "x"), 3, 2},
      {"define @f() {\n^a:\n  %x = copy 1.5 : (f32) -> f32\n  brif %x, ^b, ^b\n^b:\n  trap\n}",
       to_string(VerifierErrorCode::Condition_Mismatch), 3, 2},
      {"define @f() {\n^a:\n  brif 1.5, ^b, ^b\n^b:\n  trap\n}", to_string(VerifierErrorCode::Condition_Mismatch), 2,
       2},
      {"@a = global <{ f32 @a }>", to_string(VerifierErrorCode::DataType_Mismatch, "a"), 0, 15},
      {"@a = global <{ i8 0, i8 @a }>", to_string(VerifierErrorCode::DataType_Mismatch, "a"), 0, 21},
      {"define @f() {\n^a:\n  jump ^b(1, 2)\n^b(%x: i16, %x: i16):\n  trap\n}",
       to_string(VerifierErrorCode::Parameter_Duplicate, "x"), 3, 0},
      {"define @f() {\n^a:\n  %x = copy 1 : (i32) -> i32\n  call @g(%x) : (i16) -> ()\n  ret\n}",
       to_string(VerifierErrorCode::CallArgument_Mismatch, "x"), 3, 2},
      {"define @f() {\n^a:\n  ret\n^b:\n  ret\n}", to_string(VerifierErrorCode::Block_Unreachable, "b"), 3, 0},
      {"define @f() {\n^a:\n  jump ^a\n}", to_string(VerifierErrorCode::EntrySuccessor_Unexpected, "a"), 2, 2},
      {"define @f() -> i16 {\n^a:\n  ret\n}", to_string(VerifierErrorCode::Return_Mismatch), 2, 2},
      {"define @f() {\n^a:\n  jump ^b(1)\n^b:\n  trap\n}", to_string(VerifierErrorCode::Argument_Count, "b"), 2, 2},
      {"define @f() {\n^a:\n  %x = copy 1 : (i16) -> i16\n  ret %x\n}", to_string(VerifierErrorCode::Return_Mismatch),
       3, 2},
  };
  for (const auto &[text, message, row, column] : cases) {
    INFO(text);
    const Parsed parsed(text);
    CHECK(parsed.module.functions.empty());
    CHECK(parsed.module.data.empty());
    REQUIRE(parsed.diag.count() == 1);
    const auto &[where, diagnostic] = *parsed.diag.cbegin();
    CHECK(diagnostic.message == message);
    CHECK(where.span.lower().row == row);
    CHECK(where.span.lower().column == column);
  }
}
