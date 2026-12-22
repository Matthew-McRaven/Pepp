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

#include <array>
#include <catch/catch.hpp>
#include <fmt/format.h>
#include <string>
#include <string_view>
#include <utility>
#include "../core/compile/backend/pep10/frame_of.hpp"
#include "../core/compile/ssa/parse_function.hpp"
#include "core/compile/backend/pep10/instruction_selector.hpp"
#include "core/compile/ir_ssa/predicate.hpp"
#include "selector_fixture.hpp"

TEST_CASE("Pep/10 wide move selection", "[scope:core][scope:core.compile][kind:int][arch:pep10]") {
  // @f moves i32 and i64 values from constants and from memory at %p and %q to the 32 bytes at %d, some by way of %u
  // and @out. %w has two definitions, so that its constant copy needs code. %x is negative, so that the copy in ^other
  // runs, since %c and %e already run copies of temporaries. %m and %n are live across the moves. Each of the 16 words
  // at %d has a different weight in %s, so swapped words change the result.
  constexpr std::string_view il = R"(@out = global <{ [4 x i8] zeroinitializer }>
define @f(%p: i16, %q: i16, %d: i16, %x: i16) -> i16 {
^start:
  %u = alloc 8 {align = 2} : (i16) -> i16
  %m = add %x, 1 : (i16, i16) -> i16
  %n = add %x, %x : (i16, i16) -> i16
  %a = load %p : (i16) -> i32
  %b = load %q : (i16) -> i64
  %c = copy %a : (i32) -> i32
  %e = copy %b : (i64) -> i64
  store.i32 %c, %d : (i32, i16) -> ()
  %d4 = add %d, 4 : (i16, i16) -> i16
  store.i64 -81985529216486896, %d4 : (i64, i16) -> ()
  %k = copy 305419896 : (i32) -> i32
  %d12 = add %d, 12 : (i16, i16) -> i16
  store.i32 %k, %d12 : (i32, i16) -> ()
  brif cmp.sgt %x, 0 : (i16, i16), ^positive, ^other

^positive:
  %w = copy %a : (i32) -> i32
  jump ^join

^other:
  %w = copy -131071 : (i32) -> i32
  jump ^join

^join:
  %d16 = add %d, 16 : (i16, i16) -> i16
  store.i32 %w, %d16 : (i32, i16) -> ()
  store.i64 %e, %u : (i64, i16) -> ()
  store.i32 %c, @out : (i32, i16) -> ()
  %r = load %u : (i16) -> i64
  %d20 = add %d, 20 : (i16, i16) -> i16
  store.i64 %r, %d20 : (i64, i16) -> ()
  %t = load @out : (i16) -> i32
  %d28 = add %d, 28 : (i16, i16) -> i16
  store.i32 %t, %d28 : (i32, i16) -> ()
  %i = copy 0 : (i16) -> i16
  %s = copy 0 : (i16) -> i16
  jump ^sum

^sum:
  %at = add %d, %i : (i16, i16) -> i16
  %v = load %at : (i16) -> i16
  %g = add %s, %s : (i16, i16) -> i16
  %s = add %g, %s : (i16, i16) -> i16
  %s = add %s, %v : (i16, i16) -> i16
  %i = add %i, 2 : (i16, i16) -> i16
  brif cmp.ne %i, 32 : (i16, i16), ^sum, ^done

^done:
  %s = add %s, %m : (i16, i16) -> i16
  %s = add %s, %n : (i16, i16) -> i16
  ret %s
}
define @main() -> i16 {
^start:
  %p = alloc 4 {align = 2} : (i16) -> i16
  %q = alloc 8 {align = 2} : (i16) -> i16
  %d = alloc 32 {align = 2} : (i16) -> i16
  store.i32 -1985229329, %p : (i32, i16) -> ()
  store.i64 72623859790382856, %q : (i64, i16) -> ()
  %v = call @f(%p, %q, %d, -100) : (i16, i16, i16, i16) -> i16
  ret %v
}
)";
  // %p arrives in A, and %q, %d and %x on the stack. The 4 bytes at %p, the 8 at %q and the 32 at %d follow those three
  // arguments.
  constexpr std::string_view caller = R"(main:    SUBSP   50,i
         LDWA    0x89AB,i
         STWA    6,s
         LDWA    0xCDEF,i
         STWA    8,s
         LDWA    0x0102,i
         STWA    10,s
         LDWA    0x0304,i
         STWA    12,s
         LDWA    0x0506,i
         STWA    14,s
         LDWA    0x0708,i
         STWA    16,s
         MOVSPA
         ADDA    10,i
         STWA    0,s
         MOVSPA
         ADDA    18,i
         STWA    2,s
         LDWA    -100,i
         STWA    4,s
         MOVSPA
         ADDA    6,i
         CALL    f
         ADDSP   50,i
         RET
out:     .BLOCK  4
)";
  check_random_assignments(il, caller, 25);
}

TEST_CASE("Pep/10 wide arithmetic selection", "[scope:core][scope:core.compile][kind:int][arch:pep10]") {
  // Each pair of operands in @pairs covers different paths through words 1 and 2 of an i64 add and sub:
  //   pair  add word 1  add word 2  sub word 1  sub word 2
  //   0     in, out     0xFFFF      0           in, out
  //   1     0xFFFF      in          in          none
  //   2     out         in, out     out         0
  //   3     in          none        in, out     in
  // "in" is a carry or borrow from the word below, and "out" is a carry or borrow to the word above. "0xFFFF" is a
  // carry into a left word of 0xFFFF, and "0" is a borrow into a left word of 0. A carry and a borrow also reach word 3
  // in pairs 0 and 2.
  // @f runs add, sub, neg, and, or and xor on each pair as i64 and on its low halves as i32, so that word 1 of an i32
  // sub runs with and without a borrow. Each of the 48 words at @res has a different weight in %s. The final
  // assignments to %a and %b write each result into an operand's slot. %i and %s are live across the operations, so
  // that some seeds must push a register.
  constexpr std::string_view il = R"(@pairs = global <{
  i64 -2141461627109624164, i64 -3371225796063526913,
  i64 8853816661111717396, i64 2623346785575436287,
  i64 7624312695364094929, i64 281474976667838,
  i64 -3520126062732988941, i64 -7296957295941582849
}>
@res = global <{ [96 x i8] zeroinitializer }>
define @f() -> i16 {
^start:
  %i = copy 0 : (i16) -> i16
  %s = copy 0 : (i16) -> i16
  jump ^pair

^pair:
  %p = add @pairs, %i : (i16, i16) -> i16
  %q = add %p, 8 : (i16, i16) -> i16
  %pl = add %p, 4 : (i16, i16) -> i16
  %ql = add %p, 12 : (i16, i16) -> i16
  %a = load %p : (i16) -> i64
  %b = load %q : (i16) -> i64
  %c = load %pl : (i16) -> i32
  %d = load %ql : (i16) -> i32
  %add4 = add %c, %d : (i32, i32) -> i32
  %sub4 = sub %c, %d : (i32, i32) -> i32
  %neg4 = neg %c : (i32) -> i32
  %and4 = and %c, %d : (i32, i32) -> i32
  %or4 = or %c, %d : (i32, i32) -> i32
  %xor4 = xor %c, %d : (i32, i32) -> i32
  %add8 = add %a, %b : (i64, i64) -> i64
  %sub8 = sub %a, %b : (i64, i64) -> i64
  %neg8 = neg %a : (i64) -> i64
  %and8 = and %a, %b : (i64, i64) -> i64
  %or8 = or %a, %b : (i64, i64) -> i64
  %xor8 = xor %a, %b : (i64, i64) -> i64
  %k = sub 1085102592571150095, %a : (i64, i64) -> i64
  %b = sub %a, %b : (i64, i64) -> i64
  %a = add %a, 81985529216486895 : (i64, i64) -> i64
  store.i32 %add4, @res : (i32, i16) -> ()
  store.i32 %sub4, @res+4 : (i32, i16) -> ()
  store.i32 %neg4, @res+8 : (i32, i16) -> ()
  store.i32 %and4, @res+12 : (i32, i16) -> ()
  store.i32 %or4, @res+16 : (i32, i16) -> ()
  store.i32 %xor4, @res+20 : (i32, i16) -> ()
  store.i64 %add8, @res+24 : (i64, i16) -> ()
  store.i64 %sub8, @res+32 : (i64, i16) -> ()
  store.i64 %neg8, @res+40 : (i64, i16) -> ()
  store.i64 %and8, @res+48 : (i64, i16) -> ()
  store.i64 %or8, @res+56 : (i64, i16) -> ()
  store.i64 %xor8, @res+64 : (i64, i16) -> ()
  store.i64 %k, @res+72 : (i64, i16) -> ()
  store.i64 %b, @res+80 : (i64, i16) -> ()
  store.i64 %a, @res+88 : (i64, i16) -> ()
  %n = copy 0 : (i16) -> i16
  jump ^sum

^sum:
  %at = add @res, %n : (i16, i16) -> i16
  %v = load %at : (i16) -> i16
  %g = add %s, %s : (i16, i16) -> i16
  %s = add %g, %s : (i16, i16) -> i16
  %s = add %s, %v : (i16, i16) -> i16
  %n = add %n, 2 : (i16, i16) -> i16
  brif cmp.ne %n, 96 : (i16, i16), ^sum, ^next

^next:
  %i = add %i, 16 : (i16, i16) -> i16
  brif cmp.ne %i, 64 : (i16, i16), ^pair, ^done

^done:
  ret %s
}
define @main() -> i16 {
^start:
  %r = call @f() : () -> i16
  ret %r
}
)";
  constexpr std::string_view caller = R"(main:    CALL    f
         RET
pairs:   .WORD   0xE247
         .WORD   0xFFFF
         .WORD   0x0000
         .WORD   0x369C
         .WORD   0xD136
         .WORD   0xFFFF
         .WORD   0xFFFF
         .WORD   0xFFFF
         .WORD   0x7ADF
         .WORD   0x1357
         .WORD   0xFFFF
         .WORD   0xBE14
         .WORD   0x2468
         .WORD   0x0000
         .WORD   0x9CE2
         .WORD   0xFFFF
         .WORD   0x69CF
         .WORD   0x0000
         .WORD   0x47AD
         .WORD   0x8BD1
         .WORD   0x0000
         .WORD   0xFFFF
         .WORD   0xFFFF
         .WORD   0x58BE
         .WORD   0xCF25
         .WORD   0xFFFF
         .WORD   0x1234
         .WORD   0xADF3
         .WORD   0x9ABC
         .WORD   0x0000
         .WORD   0x1234
         .WORD   0xFFFF
res:     .BLOCK  96
)";
  check_random_assignments(il, caller, 25);

  // With every operand in a slot and a register free, the code is 9 bytes for word 0. For the last word, it is 13 bytes
  // in an add and 15 in a sub.
  ssa::Module module;
  support::SourceFileTable sources;
  const ssa::Function &fn = parse_function(R"(define @f(%p: i16) -> i16 {
^start:
  %a = load %p : (i16) -> i32
  %b = load %p : (i16) -> i32
  %c = add %a, %b : (i32, i32) -> i32
  %d = sub %a, %b : (i32, i32) -> i32
  store.i32 %c, %p : (i32, i16) -> ()
  store.i32 %d, %p : (i32, i16) -> ()
  ret 0
}
)",
                                           module, sources);
  SelectorFixture fixture(fn, module);
  const ralloc::RegisterAssignment assignment = in_memory(fn);
  const backend::pep10::FrameLayout frame = frame_of(fn, module, assignment);
  backend::pep10::InstructionSelector selector(fixture.info(frame, assignment), fixture.streamer);
  CHECK(selector.size_in_bytes({fn.start(), 2}) == 22);
  CHECK(selector.size_in_bytes({fn.start(), 3}) == 24);
}

TEST_CASE("Pep/10 wide comparison selection", "[scope:core][scope:core.compile][kind:int][arch:pep10]") {
  // The first pair holds equal values. Each other pair differs in one word, from word 3 down to word 0, where 0x8000 is
  // above 1 as an unsigned word but below it as a signed one.
  constexpr std::array<std::pair<u64, u64>, 5> pairs{{{0, 0},
                                                      {0x8000'0000'0000'0000, 0x0001'0000'0000'0000},
                                                      {0x0000'8000'0000'0000, 0x0000'0001'0000'0000},
                                                      {0x0000'0000'8000'0000, 0x0000'0000'0001'0000},
                                                      {0x0000'0000'0000'8000, 0x0000'0000'0000'0001}}};
  std::string il_items, word_lines;
  for (const auto &[a, b] : pairs) {
    il_items +=
        fmt::format("{}\n  i64 {}, i64 {}", il_items.empty() ? "" : ",", static_cast<i64>(a), static_cast<i64>(b));
    for (const u64 value : {a, b})
      for (const u32 shift : {48, 32, 16, 0})
        word_lines +=
            fmt::format("{:9}.WORD   0x{:04X}\n", word_lines.empty() ? "pairs:" : "", (value >> shift) & 0xFFFF);
  }

  // @f compares each pair as i64 and its low halves as i32. Each block before the last triples %r and adds 1 if its
  // brif holds, and the last triples %r and adds each cmp's result. Since 3 is odd, one wrong result always changes %r.
  // %i and %r are live across the comparisons, so that some seeds must push a register. In alternate blocks, the true
  // target is next in layout order.
  std::string il = fmt::format(R"(@pairs = global <{{{}
}}>
define @f() -> i16 {{
^start:
  %i = copy 0 : (i16) -> i16
  %r = copy 0 : (i16) -> i16
  jump ^pair

^pair:
  %p = add @pairs, %i : (i16, i16) -> i16
  %q = add %p, 8 : (i16, i16) -> i16
  %pl = add %p, 4 : (i16, i16) -> i16
  %ql = add %p, 12 : (i16, i16) -> i16
  %a = load %p : (i16) -> i64
  %b = load %q : (i16) -> i64
  %c = load %pl : (i16) -> i32
  %d = load %ql : (i16) -> i32
  jump ^c0
)",
                               il_items);
  u32 count = 0;
  const auto append_branch = [&](std::string_view brif) {
    const auto taken = fmt::format("^y{}:\n  %r = add %r, 1 : (i16, i16) -> i16\n  jump ^c{}\n", count, count + 1);
    const auto skipped = fmt::format("^n{}:\n  jump ^c{}\n", count, count + 1);
    il += fmt::format("^c{0}:\n  %t{0} = add %r, %r : (i16, i16) -> i16\n  %r = add %t{0}, %r : (i16, i16) -> i16\n"
                      "  {1}, ^y{0}, ^n{0}\n{2}{3}",
                      count, brif, count % 2 ? skipped : taken, count % 2 ? taken : skipped);
    ++count;
  };
  using enum ssa::Predicate;
  constexpr std::array<std::array<std::string_view, 3>, 6> operands{{{"%a", "%b", "i64"},
                                                                     {"%b", "%a", "i64"},
                                                                     {"%a", "0", "i64"},
                                                                     {"%c", "%d", "i32"},
                                                                     {"%d", "%c", "i32"},
                                                                     {"%c", "0", "i32"}}};
  for (const ssa::Predicate predicate : {Eq, Ne, Slt, Sle, Sgt, Sge, Ult, Ule, Ugt, Uge})
    for (const auto &[left, right, type] : operands)
      append_branch(
          fmt::format("brif cmp.{0} {1}, {2} : ({3}, {3})", ssa::predicate_name(predicate), left, right, type));
  append_branch("brif %a");
  append_branch("brif %c");

  il += fmt::format("^c{}:\n", count);
  u32 cmps = 0;
  for (const ssa::Predicate predicate : {Eq, Slt, Ult})
    for (const auto &[left, right, type] : {operands[0], operands[3]}) {
      il += fmt::format("  %v{0} = cmp.{1} {2}, {3} : ({4}, {4}) -> i16\n  %u{0} = add %r, %r : (i16, i16) -> i16\n"
                        "  %r = add %u{0}, %r : (i16, i16) -> i16\n  %r = add %r, %v{0} : (i16, i16) -> i16\n",
                        cmps, ssa::predicate_name(predicate), left, right, type);
      ++cmps;
    }
  il += R"(  %i = add %i, 16 : (i16, i16) -> i16
  brif cmp.ne %i, 80 : (i16, i16), ^pair, ^done

^done:
  ret %r
}
define @main() -> i16 {
^start:
  %s = call @f() : () -> i16
  ret %s
}
)";
  check_random_assignments(il, "main:    CALL    f\n         RET\n" + word_lines, 25);

  // Storing the result from the flags takes 10 bytes for ult, and 14 for slt and eq, which must first move N or Z into
  // C.
  ssa::Module module;
  support::SourceFileTable sources;
  const ssa::Function &fn = parse_function(R"(define @f(%p: i16) -> i16 {
^start:
  %a = load %p : (i16) -> i32
  %b = load %p : (i16) -> i32
  %u = cmp.ult %a, %b : (i32, i32) -> i16
  %s = cmp.slt %a, %b : (i32, i32) -> i16
  %e = cmp.eq %a, 0 : (i32, i32) -> i16
  %n = cmp.slt %a, 0 : (i32, i32) -> i16
  %v = add %u, %s : (i16, i16) -> i16
  %w = add %e, %n : (i16, i16) -> i16
  %x = add %v, %w : (i16, i16) -> i16
  ret %x
}
)",
                                           module, sources);
  SelectorFixture fixture(fn, module);
  const ralloc::RegisterAssignment assignment = in_memory(fn);
  const backend::pep10::FrameLayout frame = frame_of(fn, module, assignment);
  backend::pep10::InstructionSelector selector(fixture.info(frame, assignment), fixture.streamer);
  CHECK(selector.size_in_bytes({fn.start(), 2}) == 15 + 10);
  CHECK(selector.size_in_bytes({fn.start(), 3}) == 17 + 14);
  CHECK(selector.size_in_bytes({fn.start(), 4}) == 6 + 14);
  CHECK(selector.size_in_bytes({fn.start(), 5}) == 3 + 14);
}

TEST_CASE("Pep/10 wide call selection", "[scope:core][scope:core.compile][kind:int][arch:pep10]") {
  // Only @f is selected, so it calls itself to depth 2 to test both sides of a wide call. @g and @h take a wide first
  // argument and return it, and we write their assembly by hand. %m and %l are live across the calls, so that some
  // seeds must save A and X. The recursive call stores its result in one of its arguments. @main gives each word of
  // @f's result a different weight, so swapped words change A.
  constexpr std::string_view program = R"(define @f(%n: i16, %x: i32, %y: i64, %k: i16) -> {type} {{
^start:
  %t = alloc 8 {{align = 2}} : (i16) -> i16
  brif cmp.eq %n, 0 : (i16, i16), ^base, ^recurse

^base:
  ret {constant}

^recurse:
  %m = sub %n, 1 : (i16, i16) -> i16
  %l = add %k, %n : (i16, i16) -> i16
  call @f(0, %x, %y, %k) : (i16, i32, i64, i16) -> {type}
  %q = call @g(%x) : (i32) -> i32
  %u = call @h(%y) : (i64) -> i64
  %v = call @h(%y) : (i64) -> i64
  %w = call @g(%x) : (i32) -> i32
  %c = call @g(305419896) : (i32) -> i32
  %d = call @h(72623859790382856) : (i64) -> i64
  {result} = call @f(%m, %x, %y, %l) : (i16, i32, i64, i16) -> {type}
  %a = add %x, %w : (i32, i32) -> i32
  %z = xor %a, %c : (i32, i32) -> i32
  store %m, %t : (i16, i16) -> ()
  %t2 = add %t, 2 : (i16, i16) -> i16
  store %l, %t2 : (i16, i16) -> ()
  %t4 = add %t, 4 : (i16, i16) -> i16
  store.i32 %z, %t4 : (i32, i16) -> ()
  %e = load %t : (i16) -> i64
  %s = add %y, %v : (i64, i64) -> i64
  %o = sub %s, %d : (i64, i64) -> i64
  %r = add %o, %e : (i64, i64) -> i64
{ret}
}}
define @g(%x: i32) -> i32 {{
^start:
  ret %x
}}
define @h(%x: i64) -> i64 {{
^start:
  ret %x
}}
define @main() -> i16 {{
^start:
  %b = alloc {size} {{align = 2}} : (i16) -> i16
  %r = call @f(2, 287454020, 1234605616436508552, 4660) : (i16, i32, i64, i16) -> {type}
  store.{type} %r, %b : ({type}, i16) -> ()
  %s = load %b : (i16) -> i16
  %i = copy 2 : (i16) -> i16
  jump ^sum

^sum:
  %p = add %b, %i : (i16, i16) -> i16
  %v = load %p : (i16) -> i16
  %t = add %s, %s : (i16, i16) -> i16
  %s = add %t, %s : (i16, i16) -> i16
  %s = add %s, %v : (i16, i16) -> i16
  %i = add %i, 2 : (i16, i16) -> i16
  brif cmp.ne %i, {size} : (i16, i16), ^sum, ^done

^done:
  ret %s
}}
)";
  constexpr std::string_view callees = R"(g:       LDWX    2,s
         LDWA    4,s
         RET
h:       LDWX    2,s
         LDWA    4,s
         STWA    0,x
         LDWA    6,s
         STWA    2,x
         LDWA    8,s
         STWA    4,x
         LDWA    10,s
         STWA    6,x
         RET
)";

  // An i64 result returns through the hidden pointer at 0,s. The caller reserves its 8 bytes above the arguments.
  constexpr std::string_view i64_caller = R"(main:    SUBSP   24,i
         LDWA    0x1122,i
         STWA    2,s
         LDWA    0x3344,i
         STWA    4,s
         LDWA    0x1122,i
         STWA    6,s
         LDWA    0x3344,i
         STWA    8,s
         LDWA    0x5566,i
         STWA    10,s
         LDWA    0x7788,i
         STWA    12,s
         LDWA    0x1234,i
         STWA    14,s
         MOVSPA
         ADDA    16,i
         STWA    0,s
         LDWA    2,i
         CALL    f
         LDWA    16,s
         STWA    0,s
         ADDA    0,s
         ADDA    0,s
         ADDA    18,s
         STWA    0,s
         ADDA    0,s
         ADDA    0,s
         ADDA    20,s
         STWA    0,s
         ADDA    0,s
         ADDA    0,s
         ADDA    22,s
         ADDSP   24,i
         RET
)";
  const std::string returns_i64 =
      fmt::format(fmt::runtime(program), fmt::arg("type", "i64"), fmt::arg("constant", "-81985529216486896"),
                  fmt::arg("result", "%y"), fmt::arg("ret", "  ret %r"), fmt::arg("size", 8));
  check_random_assignments(returns_i64, std::string(i64_caller) + std::string(callees), 25);

  // An i32 result returns its low word in A and its high word in X.
  constexpr std::string_view i32_caller = R"(main:    SUBSP   14,i
         LDWA    0x1122,i
         STWA    0,s
         LDWA    0x3344,i
         STWA    2,s
         LDWA    0x1122,i
         STWA    4,s
         LDWA    0x3344,i
         STWA    6,s
         LDWA    0x5566,i
         STWA    8,s
         LDWA    0x7788,i
         STWA    10,s
         LDWA    0x1234,i
         STWA    12,s
         LDWA    2,i
         CALL    f
         STWA    2,s
         STWX    0,s
         LDWA    0,s
         ADDA    0,s
         ADDA    0,s
         ADDA    2,s
         ADDSP   14,i
         RET
)";
  // Add the halves of %r, so that all of its words reach the i32 result.
  constexpr std::string_view add_halves = R"(  store.i64 %r, %t : (i64, i16) -> ()
  %low = load %t4 : (i16) -> i32
  %high = load %t : (i16) -> i32
  %sum = add %high, %low : (i32, i32) -> i32
  ret %sum)";
  const std::string returns_i32 =
      fmt::format(fmt::runtime(program), fmt::arg("type", "i32"), fmt::arg("constant", "305419896"),
                  fmt::arg("result", "%x"), fmt::arg("ret", add_halves), fmt::arg("size", 4));
  check_random_assignments(returns_i32, std::string(i32_caller) + std::string(callees), 25);
}
