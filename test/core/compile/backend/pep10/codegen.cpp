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
#include "core/compile/backend/pep10/codegen.hpp"
#include <catch.hpp>
#include <fmt/format.h>
#include <fmt/ranges.h>
#include <stdexcept>
#include <string>
#include "core/arch/pepx/asmb/pep10.hpp"
#include "core/compile/diagnostic/diagnostic_table.hpp"
#include "core/compile/source/source_table.hpp"
#include "core/compile/ssa/transforms/libcalls.hpp"
#include "core/compile/ssa/transforms/wide_integers.hpp"
#include "core/driver/executable.hpp"
#include "core/langs/asmb_pep/text_format.hpp"
#include "core/langs/ssa/parser.hpp"

namespace {
using namespace pepp::tc;

// Parses IL text, which must have no errors.
void parse_module(ssa::Module &module, std::string_view il) {
  support::SourceFileTable sources;
  DiagnosticTable diag;
  ssa::parse(diag, module, sources, il);
  for (const auto &entry : diag) UNSCOPED_INFO(entry.second.message);
  REQUIRE(diag.count() == 0);
}

// Returns the Pep/10 source of the module.
std::string lower_to_source(const ssa::Module &module, const backend::pep10::Options &options = {}) {
  AsmbContext ctx;
  backend::pep10::lower(ctx, module, options);
  return fmt::format("{}", fmt::join(format_source(pep::pep10::dialect(), ctx.lines()), "\n"));
}

// Returns the Pep/10 source of the IL text.
std::string assembly_of(std::string_view il, const backend::pep10::Options &options = {}) {
  ssa::Module module;
  parse_module(module, il);
  return lower_to_source(module, options);
}

// Returns the Pep/10 source of the IL text after the passes that replace libcalls and wide integers.
std::string assembly_after_passes(std::string_view il, const backend::pep10::Options &options = {}) {
  ssa::Module module;
  parse_module(module, il);
  ssa::expand_libcalls(module);
  ssa::expand_wide_integers(module);
  return lower_to_source(module, options);
}

// Assembles and links the source as a user program, and returns the assembler's and linker's messages.
std::string diagnostics_of(std::string source) {
  ExecutableSpec spec;
  const FormattingConfig formatting{.listings = {ListingKind::Assembler}};
  spec.sources.push_back({"codegen.pep", Pep10DriverConfig{}, formatting, std::move(source)});
  spec.link.inputs.push_back({pepp::link::LinkInput::Script{pepp::link::pep_user_script()}});
  auto result = assemble_and_link(std::move(spec));
  std::string messages;
  result.for_each_diagnostic(
      [&](const SourceDiagnostic &d) { messages += fmt::format("{}: {}\n", d.line, d.message); });
  return messages;
}
} // namespace

TEST_CASE("Pep/10 lowering of an addition", "[scope:core][scope:core.compile][kind:unit][arch:pep10]") {
  // The frame holds one scratch word and the result. The parameters sit above the frame and the return address.
  CHECK(assembly_of(R"(define @add(%a: i16, %b: i16) -> i16 {
^start:
  %r = add %a, %b : (i16, i16) -> i16
  ret %r
}
)") == R"(         .EXPORT add
add:
         SUBSP   4,i
         LDWA    6,s
         ADDA    8,s
         STWA    2,s
         LDWA    2,s
         ADDSP   4,i
         RET)");

  const auto stub = assembly_of(R"(define @one() -> i16 {
^start:
  ret 1
}
)",
                                {.entry = "one"});
  CHECK(stub == R"(         CALL    one
         STWA    2,s
         RET
         .EXPORT one
one:
         SUBSP   2,i
         LDWA    1,i
         ADDSP   2,i
         RET)");
}

TEST_CASE("Pep/10 lowering of data", "[scope:core][scope:core.compile][kind:unit][arch:pep10]") {
  // A 32-bit item is two words, high word first, and an address is a word holding the symbol.
  CHECK(assembly_of(R"(@g = global <{ i16 5, [2 x i8] zeroinitializer, i8 65, i32 65537, [2 x i8] c"hi", i16 @g }>
)") == R"(         .EXPORT g
g:
         .WORD   5
         .BLOCK  2
         .BYTE   65
         .WORD   1
         .WORD   1
         .ASCII  "hi"
         .WORD   g)");
}

TEST_CASE("Pep/10 lowering assembles", "[scope:core][scope:core.compile][kind:int][arch:pep10]") {
  // Covers memory, calls, signed and unsigned compares, both shift kinds by a constant, block-argument copies that swap
  // parameters, and a switch.
  const auto source = assembly_of(R"(@table = global <{ i16 7, i16 @main }>

define @double(%x: i16) -> i16 {
^start:
  %r = shl %x, 1 : (i16, i16) -> i16
  ret %r
}

define @main() -> i16 {
^start:
  %buf = alloc 4 {align = 2} : (i16) -> i16
  store.i8 65, %buf : (i16, i16) -> ()
  %c = load.s8 %buf : (i16) -> i16
  %t = load @table+2 : (i16) -> i16
  %e = ext.s8 %c : (i16) -> i16
  %d = call @double(%e) : (i16) -> i16
  jump ^loop(%d, 0)

^loop(%n: i16, %acc: i16):
  %below = cmp.ult %acc, %n : (i16, i16) -> i16
  brif %below, ^body, ^done

^body:
  %acc1 = add %acc, 1 : (i16, i16) -> i16
  %sh = sar %n, 3 : (i16, i16) -> i16
  %odd = cmp.slt %sh, 0 : (i16, i16) -> i16
  %next = shr %sh, 1 : (i16, i16) -> i16
  brif %odd, ^loop(%acc1, %sh), ^loop(%next, %acc1)

^done:
  switch %n, ^exit, [0: ^exit, 7: ^seven(%n)]

^seven(%v: i16):
  jump ^exit

^exit:
  ret 0
}
)",
                                  {.entry = "main"});
  INFO(source);
  CHECK(diagnostics_of(source) == "");
}

TEST_CASE("Pep/10 lowering of 32-bit integers assembles", "[scope:core][scope:core.compile][kind:int][arch:pep10]") {
  const auto source = assembly_after_passes(R"(define @twice(%x: i32) -> i32 {
^start:
  %r = add %x, %x : (i32, i32) -> i32
  ret %r
}

define @main() -> i16 {
^start:
  %v = call @twice(100000) : (i32) -> i32
  %big = cmp.ugt %v, 65535 : (i32, i32) -> i32
  %lo = trunc %v : (i32) -> i16
  %s = shl %v, 4 : (i32, i16) -> i32
  %n = sar %s, 20 : (i32, i16) -> i32
  brif %big, ^yes, ^no

^yes:
  ret 0

^no:
  ret 1
}
)",
                                  {.entry = "main"});
  INFO(source);
  CHECK(diagnostics_of(source) == "");
}

TEST_CASE("Pep/10 lowering rejects what it cannot lower",
          "[scope:core][scope:core.compile][kind:unit][arch:pep10][!throws]") {
  const auto lower = [](std::string_view il) {
    ssa::Module module;
    parse_module(module, il);
    AsmbContext ctx;
    backend::pep10::lower(ctx, module);
  };
  CHECK_THROWS_AS(lower(R"(define @f(%a: i16) -> i16 {
^start:
  %r = mul %a, %a : (i16, i16) -> i16
  ret %r
}
)"),
                  std::runtime_error);
  CHECK_THROWS_AS(lower(R"(define @f(%a: i16, %n: i16) -> i16 {
^start:
  %r = shl %a, %n : (i16, i16) -> i16
  ret %r
}
)"),
                  std::runtime_error);
  CHECK_THROWS_AS(lower(R"(define @f(%a: i32) -> i32 {
^start:
  ret %a
}
)"),
                  std::runtime_error);
  // A wide value is rejected even if no instruction reads it.
  CHECK_THROWS_AS(lower(R"(define @f(%a: i32) -> i16 {
^start:
  ret 0
}
)"),
                  std::runtime_error);
  CHECK_THROWS_AS(lower(R"(define @f() -> i32 {
^start:
  ret 7
}
)"),
                  std::runtime_error);
  CHECK_THROWS_AS(lower(R"(define @f() -> i16 {
^start:
  %r = call @g(100000) : (i32) -> i16
  ret %r
}
)"),
                  std::runtime_error);
}
