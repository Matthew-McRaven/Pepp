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

#include <catch/catch.hpp>
#include <string_view>
#include "../core/compile/ssa/parse_function.hpp"
#include "core/compile/backend/pep10/instruction_selector.hpp"
#include "selector_fixture.hpp"

TEST_CASE("Pep/10 memory selection", "[scope:core][scope:core.compile][kind:int][arch:pep10]") {
  // %hi sign-extends the high byte of the negative %a, and %w reads a word partly overwritten by store.i8.
  constexpr std::string_view il = R"(@g = global <{ i16 1000, i16 2000 }>
define @f(%a: i16, %b: i16) -> i16 {
^start:
  %x = alloc 6 {align = 2} : (i16) -> i16
  %p = add %x, 2 : (i16, i16) -> i16
  store %a, %p : (i16, i16) -> ()
  %hi = load.s8 %p : (i16) -> i16
  %q = add %x, 3 : (i16, i16) -> i16
  %lo = load.u8 %q : (i16) -> i16
  store %b, %x : (i16, i16) -> ()
  store.i8 %a, %x : (i16, i16) -> ()
  %w = load %x : (i16) -> i16
  %r = add %x, 4 : (i16, i16) -> i16
  store 4321, %r : (i16, i16) -> ()
  %c = load %r : (i16) -> i16
  %d = load @g+2 : (i16) -> i16
  %e = add %d, %b : (i16, i16) -> i16
  store %e, @g+2 : (i16, i16) -> ()
  %h = load @g+2 : (i16) -> i16
  %s = sub %hi, %lo : (i16, i16) -> i16
  %t = add %s, %w : (i16, i16) -> i16
  %u = add %t, %c : (i16, i16) -> i16
  %v = add %u, %h : (i16, i16) -> i16
  ret %v
}
define @main() -> i16 {
^start:
  %r = call @f(-16657, 23161) : (i16, i16) -> i16
  ret %r
}
)";
  constexpr std::string_view caller = R"(main:    LDWA    0x5A79,i
         SUBSP   2,i
         STWA    0,s
         LDWA    0xBEEF,i
         CALL    f
         ADDSP   2,i
         RET
)";
  check_random_assignments(il, caller);

  // Nothing reads the loaded values, so of the loads only the volatile ones place code.
  ssa::Module module;
  support::SourceFileTable sources;
  const ssa::Function &fn = parse_function(R"(define @f() -> i16 {
^start:
  %a = alloc 2 {align = 2} : (i16) -> i16
  %x = load 4 {volatile} : (i16) -> i16
  store 1, 4 : (i16, i16) -> ()
  %y = load 4 : (i16) -> i16
  %z = load 4 {volatile} : (i16) -> i32
  %u = load 4 : (i16) -> i32
  ret 0
}
)",
                                           module, sources);
  SelectorFixture fixture(fn, module);
  const ralloc::RegisterAssignment assignment = in_memory(fn);
  const backend::pep10::FrameLayout frame = backend::pep10::compute_frame_layout(fixture.info, assignment);
  backend::pep10::InstructionSelector selector(fixture.info, frame, fixture.labels, fixture.streamer);
  CHECK(selector.size_in_bytes({fn.start(), 1}, assignment.registers) != 0);
  CHECK(selector.size_in_bytes({fn.start(), 3}, assignment.registers) == 0);
  CHECK(selector.size_in_bytes({fn.start(), 5}, assignment.registers) == 0);
  CHECK(selector.size_in_bytes({fn.start(), 4}, assignment.registers) != 0);

  selector.select_function(assignment.registers);
  std::vector<std::string_view> volatile_mnemonics;
  for (const MachineIR *line : fixture.ctx.lines())
    if (const auto *code = dynamic_cast<const PepInstructionLine *>(line); code && code->instruction.is_volatile)
      volatile_mnemonics.push_back(code->instruction.row->mnemonic);
  // %x loads one word, and %z loads two. The trial of %z just above must not mark the prologue, which reserves %a.
  CHECK(volatile_mnemonics == std::vector<std::string_view>{"LDWA", "LDWA", "LDWA"});
}

TEST_CASE("Pep/10 pointer selection", "[scope:core][scope:core.compile][kind:int][arch:pep10]") {
  // @f loads and stores through pointers into %arr and @g offset by %a, and stores, adds and subtracts slot addresses.
  // %a is 2, so %h reads back the store through %gp.
  constexpr std::string_view il = R"(@g = global <{ i16 1000, i16 2000 }>
define @f(%a: i16, %b: i16) -> i16 {
^start:
  %arr = alloc 8 {align = 2} : (i16) -> i16
  %p = add %arr, %a : (i16, i16) -> i16
  store %b, %p : (i16, i16) -> ()
  %hi = load.s8 %p : (i16) -> i16
  %q = add %p, 2 : (i16, i16) -> i16
  store 4321, %q : (i16, i16) -> ()
  store.i8 %a, %q : (i16, i16) -> ()
  %w = load %q : (i16) -> i16
  %gp = add @g, %a : (i16, i16) -> i16
  %e = load %gp : (i16) -> i16
  %m = add %e, %b : (i16, i16) -> i16
  store %m, %gp : (i16, i16) -> ()
  %h = load @g+2 : (i16) -> i16
  store %arr, %q : (i16, i16) -> ()
  %r = load %q : (i16) -> i16
  %n = sub %p, %r : (i16, i16) -> i16
  store %p, %arr : (i16, i16) -> ()
  %pp = load %arr : (i16) -> i16
  %v = load %pp : (i16) -> i16
  %k = sub %p, %arr : (i16, i16) -> i16
  %x4 = add %arr, 4 : (i16, i16) -> i16
  %d = sub %x4, %arr : (i16, i16) -> i16
  store %p, %p : (i16, i16) -> ()
  %pv = load %p : (i16) -> i16
  %z = sub %pv, %p : (i16, i16) -> i16
  %s1 = add %hi, %w : (i16, i16) -> i16
  %s2 = add %s1, %h : (i16, i16) -> i16
  %s3 = xor %s2, %v : (i16, i16) -> i16
  %t1 = add %s3, %s3 : (i16, i16) -> i16
  %s4 = sub %t1, %n : (i16, i16) -> i16
  %t2 = add %s4, %s4 : (i16, i16) -> i16
  %s5 = sub %t2, %k : (i16, i16) -> i16
  %t3 = add %s5, %s5 : (i16, i16) -> i16
  %s6 = sub %t3, %d : (i16, i16) -> i16
  %s7 = add %s6, %z : (i16, i16) -> i16
  ret %s7
}
define @main() -> i16 {
^start:
  %r = call @f(2, -16657) : (i16, i16) -> i16
  ret %r
}
)";
  constexpr std::string_view caller = R"(main:    LDWA    0xBEEF,i
         SUBSP   2,i
         STWA    0,s
         LDWA    2,i
         CALL    f
         ADDSP   2,i
         RET
)";
  check_random_assignments(il, caller);
}

TEST_CASE("Pep/10 indexed address selection", "[scope:core][scope:core.compile][kind:int][arch:pep10]") {
  // %p1 to %p8 each have one use, so their accesses use sx mode. The access through %p9 uses x mode if X holds
  // %p9. %i, %b and %old live throughout, so some accesses find A and X in use.
  constexpr std::string_view il = R"(define @f(%i: i16, %b: i16) -> i16 {
^start:
  %arr = alloc 14 {align = 2} : (i16) -> i16
  %old = add %b, 5 : (i16, i16) -> i16
  %p1 = add %arr, %i : (i16, i16) -> i16
  store %b, %p1 : (i16, i16) -> ()
  %four = add %arr, 4 : (i16, i16) -> i16
  %p2 = add %i, %four : (i16, i16) -> i16
  store.i32 -305419896, %p2 : (i32, i16) -> ()
  %five = add %arr, 5 : (i16, i16) -> i16
  %p3 = add %five, %i : (i16, i16) -> i16
  store.i8 %i, %p3 : (i16, i16) -> ()
  %ten = add %arr, 10 : (i16, i16) -> i16
  %p4 = add %ten, %i : (i16, i16) -> i16
  store %arr, %p4 : (i16, i16) -> ()
  %p5 = add %arr, %i : (i16, i16) -> i16
  %x = load %p5 : (i16) -> i16
  %p6 = add %arr, %i : (i16, i16) -> i16
  %c = load.s8 %p6 : (i16) -> i16
  %p7 = add %four, %i : (i16, i16) -> i16
  %w = load %p7 : (i16) -> i32
  %p8 = add %ten, %i : (i16, i16) -> i16
  %a = load %p8 : (i16) -> i16
  %zero = sub %a, %arr : (i16, i16) -> i16
  %p9 = add %a, 6 : (i16, i16) -> i16
  %v = load %p9 : (i16) -> i32
  %low = trunc %v : (i32) -> i16
  %s = shr %w, 16 : (i32, i16) -> i32
  %high = trunc %s : (i32) -> i16
  %t1 = add %x, %x : (i16, i16) -> i16
  %s1 = add %t1, %c : (i16, i16) -> i16
  %t2 = add %s1, %s1 : (i16, i16) -> i16
  %s2 = add %t2, %low : (i16, i16) -> i16
  %t3 = add %s2, %s2 : (i16, i16) -> i16
  %s3 = add %t3, %high : (i16, i16) -> i16
  %t4 = add %s3, %s3 : (i16, i16) -> i16
  %s4 = add %t4, %zero : (i16, i16) -> i16
  %s5 = add %s4, %old : (i16, i16) -> i16
  %s6 = add %s5, %i : (i16, i16) -> i16
  %s7 = xor %s6, %b : (i16, i16) -> i16
  ret %s7
}
define @main() -> i16 {
^start:
  %r = call @f(2, -16657) : (i16, i16) -> i16
  ret %r
}
)";
  constexpr std::string_view caller = R"(main:    LDWA    0xBEEF,i
         SUBSP   2,i
         STWA    0,s
         LDWA    2,i
         CALL    f
         ADDSP   2,i
         RET
)";
  check_random_assignments(il, caller);

  ssa::Module module;
  support::SourceFileTable sources;
  parse_module("form tac\n" + std::string(il), module, sources);
  const ssa::Function &fn = *module.functions[0];
  ralloc::RegisterAssignment assignment = in_memory(fn);
  CHECK(select_source(fn, module, assignment).contains(",sx"));
  assignment.registers[find_tmp(fn, module, "p9").value] = backend::pep10::register_x;
  CHECK(select_source(fn, module, assignment).contains("8,x"));
}

TEST_CASE("Pep/10 equivalent memory selection", "[scope:core][scope:core.compile][kind:int][arch:pep10]") {
  // Three values need slots: a store overwrites the source of %kept, %ptr is an address, and %o overlaps its source.
  constexpr std::string_view il = R"(@g = global <{ i16 4660, i16 22136 }>
@h = global <{ i16 1, i16 20, i16 300 }>
define @f(%a: i16, %b: i16) -> i16 {
^start:
  %arr = alloc 4 {align = 2} : (i16) -> i16
  %p = add %arr, 2 : (i16, i16) -> i16
  %x = load @g+2 : (i16) -> i16
  %w = load @g : (i16) -> i32
  %kept = load @g+2 : (i16) -> i16
  %y = add %a, %x : (i16, i16) -> i16
  %hi = shr %x, 8 : (i16, i16) -> i16
  %sum = add %w, %w : (i32, i32) -> i32
  store %y, @g+2 : (i16, i16) -> ()
  store %sum, %arr : (i32, i16) -> ()
  %v = load %p : (i16) -> i16
  %t1 = xor %kept, %v : (i16, i16) -> i16
  store @g, %arr : (i16, i16) -> ()
  %ptr = load %arr : (i16) -> i16
  %z = load %ptr : (i16) -> i16
  %t2 = add %t1, %z : (i16, i16) -> i16
  %t3 = add %t2, %hi : (i16, i16) -> i16
  %t4 = add %t3, %t3 : (i16, i16) -> i16
  %t5 = add %t4, %y : (i16, i16) -> i16
  %o = load @h+2 : (i16) -> i32
  store %o, @h : (i32, i16) -> ()
  %q = load @h : (i16) -> i16
  %t6 = add %t5, %q : (i16, i16) -> i16
  %t7 = xor %t6, %b : (i16, i16) -> i16
  ret %t7
}
define @main() -> i16 {
^start:
  %r = call @f(2, -16657) : (i16, i16) -> i16
  ret %r
}
)";
  constexpr std::string_view caller = R"(main:    LDWA    0xBEEF,i
         SUBSP   2,i
         STWA    0,s
         LDWA    2,i
         CALL    f
         ADDSP   2,i
         RET
)";
  check_random_assignments(il, caller);

  ssa::Module module;
  support::SourceFileTable sources;
  parse_module("form tac\n" + std::string(il), module, sources);
  const ssa::Function &fn = *module.functions[0];
  CHECK(select_source(fn, module, in_memory(fn)).contains("LDBA    g+2,d"));
}
