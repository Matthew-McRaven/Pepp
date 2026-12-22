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

#include "core/compile/backend/pep10/instruction_selector.hpp"
#include <algorithm>
#include <array>
#include <catch/catch.hpp>
#include <fmt/format.h>
#include <fmt/ranges.h>
#include <random>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#include "../../ssa/parse_function.hpp"
#include "core/arch/pepx/asmb/pep10.hpp"
#include "core/compile/backend/pep10/calling_convention.hpp"
#include "core/compile/backend/pep10/slot_labels.hpp"
#include "core/compile/ir_ssa/analysis/cfg.hpp"
#include "core/compile/ir_ssa/analysis/liveness.hpp"
#include "core/compile/ir_ssa/interpret/interpreter.hpp"
#include "core/compile/ir_ssa/predicate.hpp"
#include "core/compile/ralloc/conflict_graph.hpp"
#include "core/compile/ralloc/instruction_cfg.hpp"
#include "core/langs/asmb_pep/text_format.hpp"
#include "core/langs/ssa/parser.hpp"
#include "frame_of.hpp"
#include "run_main.hpp"

namespace {
using namespace pepp::tc;

// Returns an assignment that puts every value of the function in memory.
ralloc::RegisterAssignment in_memory(const ssa::Function &fn) {
  return {std::vector<ralloc::RegisterID>(fn.tmps.size())};
}

// The selection state of one function.
struct SelectorFixture {
  SelectorFixture(const ssa::Function &fn, const ssa::Module &module) : fn(fn), module(module) {
    backend::pep10::define_symbols(ctx, module);
    labels = backend::pep10::create_slot_labels(frame_of(fn, module, in_memory(fn)), ctx);
  }
  backend::pep10::FunctionLoweringInfo info(const backend::pep10::FrameLayout &frame,
                                            const ralloc::RegisterAssignment &assignment) const {
    return {.fn = fn,
            .module = module,
            .frame = frame,
            .assignment = assignment,
            .labels = labels,
            .base_offsets = base_offsets,
            .liveness = liveness};
  }

  const ssa::Function &fn;
  const ssa::Module &module;
  const ssa::ControlFlowGraph cfg{fn};
  const ssa::BaseOffsets base_offsets{fn, cfg, ssa::UseDefLists(fn)};
  const ssa::InstructionLiveness liveness{fn, ssa::Liveness(fn, cfg)};
  AsmbContext ctx;
  Streamer<PepInstruction> streamer{ctx};
  std::vector<pepp::core::symbol::Entry *> labels;
};

// Returns Pep/10 source for the function, using the assignment's registers.
std::string select_source(const ssa::Function &fn, const ssa::Module &module,
                          const ralloc::RegisterAssignment &assignment) {
  SelectorFixture fixture(fn, module);
  const backend::pep10::FrameLayout frame = frame_of(fn, module, assignment);
  backend::pep10::InstructionSelector(fixture.info(frame, assignment), fixture.streamer).select_function();
  backend::pep10::append_slot_equates(fn, module, frame, fixture.labels, fixture.streamer);
  return fmt::format("{}", fmt::join(format_source(pep::pep10::dialect(), fixture.ctx.lines()), "\n"));
}

// Returns a random assignment of the function's variables to memory, A and X. A variable stays in memory if a
// conflicting variable already has the drawn register.
ralloc::RegisterAssignment random_assignment(const ssa::Function &fn, const ralloc::ConflictGraph &conflicts,
                                             u32 seed) {
  constexpr std::array registers{ralloc::RegisterID{}, backend::pep10::register_a, backend::pep10::register_x};
  ralloc::RegisterAssignment ret = in_memory(fn);
  // The engine's output is the same in every standard library, but a distribution's is not.
  std::mt19937 rng(seed);
  for (u32 variable = 0; variable < conflicts.tmps.size(); ++variable) {
    const ralloc::RegisterID reg = registers[rng() % registers.size()];
    const auto holds = [&](u32 other) { return ret.registers[conflicts.tmps[other].value] == reg; };
    if (std::ranges::none_of(conflicts.graph.neighbors(variable), holds))
      ret.registers[conflicts.tmps[variable].value] = reg;
  }
  return ret;
}

// Selects instructions for the @main of the IL text with every value in memory, runs the program, and checks that A
// equals the IL interpreter's result.
void check_main(std::string_view il) {
  INFO(il);
  ssa::Module module;
  support::SourceFileTable sources;
  const ssa::Function &fn = parse_function(il, module, sources);
  const i64 expected = ssa::run(module, "main").value().value();

  CHECK(run_main(select_source(fn, module, in_memory(fn))).a == static_cast<u16>(expected));
}

// Selects @f, the first function of the IL text, under random assignments. Appends each result to the caller's
// assembly, runs it, and checks that A equals the IL interpreter's result for @main. A test of wide values may pass
// fewer seeds, since only its other values vary between assignments.
void check_random_assignments(std::string_view il, std::string_view assembly, u32 seed_count = 100) {
  DiagnosticTable diag;
  ssa::Module module;
  support::SourceFileTable sources;
  ssa::parse(diag, module, sources, il);
  for (const auto &[where, diagnostic] : diag) UNSCOPED_INFO(where.physical_line() << ": " << diagnostic.message);
  REQUIRE(diag.count() == 0);
  const i64 expected = ssa::run(module, "main").value().value();
  const ssa::Function &fn = *module.functions[0];
  const ssa::InstructionLiveness liveness(fn, ssa::Liveness(fn, ssa::ControlFlowGraph(fn)));
  const ralloc::ConflictGraph conflicts = ralloc::build_conflict_graph(fn, ralloc::build_instruction_cfg(fn), liveness);
  for (u32 seed = 0; seed < seed_count; ++seed) {
    CAPTURE(seed);
    const auto source = std::string(assembly) + select_source(fn, module, random_assignment(fn, conflicts, seed));
    CHECK(run_main(source).a == static_cast<u16>(expected));
  }
}
} // namespace

TEST_CASE("Pep/10 instruction selection", "[scope:core][scope:core.compile][kind:int][arch:pep10]") {
  check_main(R"(define @main() -> i16 {
^start:
  ret 5
}
)");
  // The alloc gives the function a frame, so the prologue and epilogue adjust SP.
  check_main(R"(define @main() -> i16 {
^start:
  %x = alloc 4 {align = 2} : (i16) -> i16
  ret -3
}
)");

  // %e and %g exist only to keep %a and %b live past the copy to %d.
  constexpr std::string_view moves = R"(define @f(%a: i16, %b: i16, %c: i16) -> i16 {{
^start:
  %d = copy %c : (i16) -> i16
  %e = copy %a : (i16) -> i16
  %g = copy %b : (i16) -> i16
  ret {}
}}
)";
  constexpr std::string_view caller = R"(main:    SUBSP   4,i
         LDWA    0x5A79,i
         STWA    0,s
         LDWA    0x9BCD,i
         STWA    2,s
         LDWA    0x1234,i
         CALL    f
         ADDSP   4,i
         RET
)";
  constexpr ralloc::RegisterID a = backend::pep10::register_a, x = backend::pep10::register_x, none{};
  // TmpID 0 is unused, and %a, %b, %c, %d, %e and %g follow. Under the first assignment, both registers hold live
  // values at the copy of %c.
  const std::array<std::vector<ralloc::RegisterID>, 3> assignments{{
      {none, x, a, none, none, none, none},
      {none, none, none, none, none, none, none},
      {none, a, none, none, x, none, none},
  }};
  constexpr std::array<std::pair<std::string_view, u16>, 3> returns{{{"%a", 0x1234}, {"%b", 0x5A79}, {"%d", 0x9BCD}}};
  for (const auto &[returned, expected] : returns) {
    ssa::Module module;
    support::SourceFileTable sources;
    const ssa::Function &fn = parse_function(fmt::format(fmt::runtime(moves), returned), module, sources);
    for (std::size_t i = 0; i < assignments.size(); ++i) {
      CAPTURE(returned, i);
      const auto source = std::string(caller) + select_source(fn, module, {assignments[i]});
      CHECK(run_main(source).a == expected);
    }
  }

  // Price the copy to %d with A and X live, then with every value in memory.
  ssa::Module module;
  support::SourceFileTable sources;
  const ssa::Function &fn = parse_function(fmt::format(fmt::runtime(moves), "%d"), module, sources);
  SelectorFixture fixture(fn, module);
  ralloc::RegisterAssignment assignment{assignments[0]};
  const backend::pep10::FrameLayout frame = frame_of(fn, module, assignment);
  backend::pep10::InstructionSelector selector(fixture.info(frame, assignment), fixture.streamer);
  const ssa::InsSite copy{fn.start(), 0};
  // The copy selects SUBSP, STWA, LDWA, STWA, LDWA and ADDSP, since A must be saved.
  CHECK(selector.size_in_bytes(copy) == 18);
  assignment = in_memory(fn);
  // The copy selects LDWA and STWA.
  CHECK(selector.size_in_bytes(copy) == 6);
  CHECK(fixture.ctx.lines().empty());
}

TEST_CASE("Pep/10 arithmetic selection", "[scope:core][scope:core.compile][kind:int][arch:pep10]") {
  // %y subtracts a temporary from itself, and %w puts the all-ones constant on the left.
  constexpr std::string_view il = R"(define @f(%a: i16, %b: i16) -> i16 {
^start:
  %s = add %a, %b : (i16, i16) -> i16
  %d = sub %s, %b : (i16, i16) -> i16
  %e = sub %b, %d : (i16, i16) -> i16
  %k = sub 1000, %e : (i16, i16) -> i16
  %n = neg %k : (i16) -> i16
  %m = and %n, 4080 : (i16, i16) -> i16
  %o = or %m, %a : (i16, i16) -> i16
  %x = xor %o, %s : (i16, i16) -> i16
  %t = xor %x, -1 : (i16, i16) -> i16
  %z = add %t, %t : (i16, i16) -> i16
  %y = sub %z, %z : (i16, i16) -> i16
  %u = sub undef, %z : (i16, i16) -> i16
  %v = add %u, %y : (i16, i16) -> i16
  %w = xor -1, %v : (i16, i16) -> i16
  %r = add %w, undef : (i16, i16) -> i16
  ret %r
}
define @main() -> i16 {
^start:
  %r = call @f(4660, 23161) : (i16, i16) -> i16
  ret %r
}
)";
  constexpr std::string_view caller = R"(main:    LDWA    0x5A79,i
         SUBSP   2,i
         STWA    0,s
         LDWA    0x1234,i
         CALL    f
         ADDSP   2,i
         RET
)";
  check_random_assignments(il, caller);
}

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
g:       .WORD   1000
         .WORD   2000
)";
  check_random_assignments(il, caller);

  // All results are unused, but each volatile load must still access memory, a word at a time.
  ssa::Module module;
  support::SourceFileTable sources;
  const ssa::Function &fn = parse_function(R"(define @f() -> i16 {
^start:
  %x = load 4 {volatile} : (i16) -> i16
  %y = load 4 : (i16) -> i16
  %z = load 4 {volatile} : (i16) -> i32
  %u = load 4 : (i16) -> i32
  ret 0
}
)",
                                           module, sources);
  SelectorFixture fixture(fn, module);
  const ralloc::RegisterAssignment assignment = in_memory(fn);
  const backend::pep10::FrameLayout frame = frame_of(fn, module, assignment);
  backend::pep10::InstructionSelector selector(fixture.info(frame, assignment), fixture.streamer);
  CHECK(selector.size_in_bytes({fn.start(), 0}) == 3);
  CHECK(selector.size_in_bytes({fn.start(), 1}) == 0);
  CHECK(selector.size_in_bytes({fn.start(), 2}) == 6);
  CHECK(selector.size_in_bytes({fn.start(), 3}) == 0);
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
g:       .WORD   1000
         .WORD   2000
)";
  check_random_assignments(il, caller);
}

TEST_CASE("Pep/10 branch selection", "[scope:core][scope:core.compile][kind:int][arch:pep10]") {
  // -32768 is below 1 as a signed value and above it as an unsigned one.
  constexpr std::string_view main_il = R"(define @main() -> i16 {
^start:
  %r = call @f(-32768, 1) : (i16, i16) -> i16
  ret %r
}
)";
  constexpr std::string_view caller = R"(main:    LDWA    1,i
         SUBSP   2,i
         STWA    0,s
         LDWA    0x8000,i
         CALL    f
         ADDSP   2,i
         RET
)";

  // Each block ^cN triples %r and adds 1 if its comparison holds. Since 3 is odd, one wrong branch always changes the
  // result. %a, %b and %r stay live, so comparing values in memory can require pushing A. In alternate blocks, the true
  // target is next in layout order.
  using enum ssa::Predicate;
  constexpr std::array predicates{Eq, Ne, Slt, Sle, Sgt, Sge, Ult, Ule, Ugt, Uge};
  constexpr std::array<std::pair<std::string_view, std::string_view>, 4> operands{
      {{"%a", "%b"}, {"%b", "%a"}, {"%a", "%a"}, {"%a", "0"}}};
  std::string compares = R"(define @f(%a: i16, %b: i16) -> i16 {
^start:
  %r = copy 0 : (i16) -> i16
  jump ^c0
)";
  // The second program triples %r and adds the 0 or 1 of each cmp.
  std::string cmp_program = R"(define @f(%a: i16, %b: i16) -> i16 {
^start:
  %r = copy 0 : (i16) -> i16
)";
  u32 count = 0;
  for (const ssa::Predicate predicate : predicates)
    for (const auto &[left, right] : operands) {
      const auto taken = fmt::format("^y{}:\n  %r = add %r, 1 : (i16, i16) -> i16\n  jump ^c{}\n", count, count + 1);
      const auto skipped = fmt::format("^n{}:\n  jump ^c{}\n", count, count + 1);
      compares += fmt::format(R"(^c{0}:
  %t{0} = add %r, %r : (i16, i16) -> i16
  %r = add %t{0}, %r : (i16, i16) -> i16
  brif cmp.{1} {2}, {3} : (i16, i16), ^y{0}, ^n{0}
{4}{5})",
                              count, ssa::predicate_name(predicate), left, right, count % 2 ? skipped : taken,
                              count % 2 ? taken : skipped);
      cmp_program += fmt::format(R"(  %v{0} = cmp.{1} {2}, {3} : (i16, i16) -> i16
  %t{0} = add %r, %r : (i16, i16) -> i16
  %r = add %t{0}, %r : (i16, i16) -> i16
  %r = add %r, %v{0} : (i16, i16) -> i16
)",
                                 count, ssa::predicate_name(predicate), left, right);
      ++count;
    }
  compares += fmt::format(R"(^c{}:
  %u = add %r, %a : (i16, i16) -> i16
  %s = add %u, %b : (i16, i16) -> i16
  ret %s
}}
)",
                          count);
  check_random_assignments(compares + std::string(main_il), caller);
  // Also cover a cmp that overwrites its own operand, and a cmp of a slot address.
  cmp_program += R"(  %t = copy %a : (i16) -> i16
  %t = cmp.slt %t, %b : (i16, i16) -> i16
  %arr = alloc 2 {align = 2} : (i16) -> i16
  %p = add %arr, %a : (i16, i16) -> i16
  %w = cmp.ne %arr, %p : (i16, i16) -> i16
  %s = add %r, %r : (i16, i16) -> i16
  %r = add %s, %r : (i16, i16) -> i16
  %r = add %r, %t : (i16, i16) -> i16
  %u = add %r, %r : (i16, i16) -> i16
  %r = add %u, %r : (i16, i16) -> i16
  %r = add %r, %w : (i16, i16) -> i16
  %r = add %r, %a : (i16, i16) -> i16
  %r = add %r, %b : (i16, i16) -> i16
  ret %r
}
)";
  check_random_assignments(cmp_program + std::string(main_il), caller);

  // The first loop fills an array through %p, and the second sums it through %q. The first comparison has the array's
  // end, a slot address, on the left, and the second has it on the right.
  constexpr std::string_view loops = R"(define @f(%a: i16, %b: i16) -> i16 {
^start:
  %arr = alloc 8 {align = 2} : (i16) -> i16
  %end = add %arr, 8 : (i16, i16) -> i16
  %p = copy %arr : (i16) -> i16
  %v = copy %a : (i16) -> i16
  jump ^fill

^fill:
  store %v, %p : (i16, i16) -> ()
  %v = add %v, %b : (i16, i16) -> i16
  %p = add %p, 2 : (i16, i16) -> i16
  brif cmp.ugt %end, %p : (i16, i16), ^fill, ^filled

^filled:
  %q = copy %arr : (i16) -> i16
  %s = copy 0 : (i16) -> i16
  jump ^sum

^sum:
  %e = load %q : (i16) -> i16
  %s = add %s, %e : (i16, i16) -> i16
  %q = add %q, 2 : (i16, i16) -> i16
  brif cmp.ult %q, %end : (i16, i16), ^sum, ^done

^done:
  ret %s
}
)";
  check_random_assignments(std::string(loops) + std::string(main_il), caller);

  // 65536 is nonzero although its low word is 0.
  constexpr std::string_view conditions = R"(define @f(%a: i16, %b: i16) -> i16 {
^start:
  %zero = sub %a, %a : (i16, i16) -> i16
  brif %zero, ^wrong, ^nonzero

^nonzero:
  brif %a, ^constant, ^wrong

^constant:
  brif 65536, ^done, ^wrong

^done:
  ret %b

^wrong:
  ret 0
}
)";
  check_random_assignments(std::string(conditions) + std::string(main_il), caller);
}

TEST_CASE("Pep/10 record copy selection", "[scope:core][scope:core.compile][kind:int][arch:pep10]") {
  // @f fills %out with %a's low byte, copies parts of %s and @g into it with at least one byte between any two, and
  // hashes %out. The bytes of %s are 1 through 10. A pointer computed from %zero has an unknown base. %k1 and %k2 stay
  // live across the copies. The last copy puts all of %s in the hash, so an earlier copy that changes %s changes the
  // result.
  constexpr std::string_view il = R"(@g = global <{ i16 0, i16 0, i16 0, i16 0, i16 0 }>
define @f(%a: i16, %b: i16) -> i16 {
^start:
  %s = alloc 10 {align = 2} : (i16) -> i16
  %out = alloc 56 {align = 2} : (i16) -> i16
  %end = add %out, 56 : (i16, i16) -> i16
  %p = copy %out : (i16) -> i16
  jump ^clear

^clear:
  store.i8 %a, %p : (i16, i16) -> ()
  %p = add %p, 1 : (i16, i16) -> i16
  brif cmp.ult %p, %end : (i16, i16), ^clear, ^copy

^copy:
  store 258, %s : (i16, i16) -> ()
  %s2 = add %s, 2 : (i16, i16) -> i16
  store 772, %s2 : (i16, i16) -> ()
  %s4 = add %s, 4 : (i16, i16) -> i16
  store 1286, %s4 : (i16, i16) -> ()
  %s6 = add %s, 6 : (i16, i16) -> i16
  store 1800, %s6 : (i16, i16) -> ()
  %s8 = add %s, 8 : (i16, i16) -> i16
  store 2314, %s8 : (i16, i16) -> ()
  %zero = sub %a, %a : (i16, i16) -> i16
  %ps = add %s, %zero : (i16, i16) -> i16
  %pg = add @g, %zero : (i16, i16) -> i16
  %k1 = add %a, %b : (i16, i16) -> i16
  %k2 = xor %a, %b : (i16, i16) -> i16
  blit %ps, %ps {size = 9} : (i16, i16) -> ()
  blit %s, @g {size = 10} : (i16, i16) -> ()
  %s5 = add %s, 5 : (i16, i16) -> i16
  blit %s5, @g+2 {size = 3} : (i16, i16) -> ()
  %o1 = add %out, 1 : (i16, i16) -> i16
  blit %s, %o1 {size = 1} : (i16, i16) -> ()
  %o3 = add %out, 3 : (i16, i16) -> i16
  blit @g+1, %o3 {size = 3} : (i16, i16) -> ()
  %o7 = add %out, 7 : (i16, i16) -> i16
  blit %s, %o7 {size = 4} : (i16, i16) -> ()
  %o12 = add %out, 12 : (i16, i16) -> i16
  %q12 = add %o12, %zero : (i16, i16) -> i16
  blit %s, %q12 {size = 2} : (i16, i16) -> ()
  %o15 = add %out, 15 : (i16, i16) -> i16
  blit %pg, %o15 {size = 3} : (i16, i16) -> ()
  %o19 = add %out, 19 : (i16, i16) -> i16
  %q19 = add %o19, %zero : (i16, i16) -> i16
  blit %ps, %q19 {size = 6} : (i16, i16) -> ()
  %o26 = add %out, 26 : (i16, i16) -> i16
  %q26 = add %o26, %zero : (i16, i16) -> i16
  blit %pg, %q26 {size = 9} : (i16, i16) -> ()
  %o36 = add %out, 36 : (i16, i16) -> i16
  blit @g+4, %o36 {size = 6} : (i16, i16) -> ()
  %o54 = add %out, 54 : (i16, i16) -> i16
  %q54 = add %o54, %zero : (i16, i16) -> i16
  blit %ps, %q54 {size = 1} : (i16, i16) -> ()
  %o43 = add %out, 43 : (i16, i16) -> i16
  blit %s, %o43 {size = 10} : (i16, i16) -> ()
  %h = copy 0 : (i16) -> i16
  %r = copy %out : (i16) -> i16
  jump ^hash

^hash:
  %c = load.u8 %r : (i16) -> i16
  %h1 = add %h, %h : (i16, i16) -> i16
  %h2 = add %h1, %h : (i16, i16) -> i16
  %h = add %h2, %c : (i16, i16) -> i16
  %r = add %r, 1 : (i16, i16) -> i16
  brif cmp.ult %r, %end : (i16, i16), ^hash, ^done

^done:
  %t = add %h, %k1 : (i16, i16) -> i16
  %u = add %t, %k2 : (i16, i16) -> i16
  ret %u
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
g:       .BLOCK  10
)";
  check_random_assignments(il, caller);

  // With A and X free, the loop selects LDWX, LDWA, STWA, SUBX and BRC.
  ssa::Module module;
  support::SourceFileTable sources;
  const ssa::Function &fn = parse_function(R"(define @f() -> i16 {
^start:
  %x = alloc 6 {align = 2} : (i16) -> i16
  %y = alloc 6 {align = 2} : (i16) -> i16
  blit %x, %y {size = 6} : (i16, i16) -> ()
  ret 0
}
)",
                                           module, sources);
  SelectorFixture fixture(fn, module);
  const ralloc::RegisterAssignment assignment = in_memory(fn);
  const backend::pep10::FrameLayout frame = frame_of(fn, module, assignment);
  backend::pep10::InstructionSelector selector(fixture.info(frame, assignment), fixture.streamer);
  CHECK(selector.size_in_bytes({fn.start(), 2}) == 15);
  CHECK(selector.size_in_bytes({fn.start(), 2}) == 15);
  CHECK(fixture.ctx.lines().empty());
}

TEST_CASE("Pep/10 call selection", "[scope:core][scope:core.compile][kind:int][arch:pep10]") {
  // @f calls itself %n levels deep with %a and %b swapped, moving each into the other's register or slot. The callee
  // stores through the slot address passed last. A second call discards its result, so only its store matters. The
  // terms of %h have distinct weights, so swapped arguments change the result.
  constexpr std::string_view il = R"(@g = global <{ i16 0 }>
define @f(%a: i16, %b: i16, %n: i16, %p: i16) -> i16 {
^start:
  %x = alloc 2 {align = 2} : (i16) -> i16
  %y = alloc 2 {align = 2} : (i16) -> i16
  brif cmp.eq %n, 0 : (i16, i16), ^base, ^recurse

^base:
  store %b, %p : (i16, i16) -> ()
  ret %a

^recurse:
  %m = sub %n, 1 : (i16, i16) -> i16
  %k = add %a, %b : (i16, i16) -> i16
  %l = sub %a, %b : (i16, i16) -> i16
  %r = call @f(%b, %a, %m, %x) : (i16, i16, i16, i16) -> i16
  call @f(undef, 1000, 0, %y) : (i16, i16, i16, i16) -> i16
  store %l, %p : (i16, i16) -> ()
  %s = load %x : (i16) -> i16
  %t = load %y : (i16) -> i16
  %h1 = add %r, %r : (i16, i16) -> i16
  %h = add %h1, %r : (i16, i16) -> i16
  %h = add %h, %s : (i16, i16) -> i16
  %h2 = add %h, %h : (i16, i16) -> i16
  %h = add %h2, %h : (i16, i16) -> i16
  %h = add %h, %t : (i16, i16) -> i16
  %h3 = add %h, %h : (i16, i16) -> i16
  %h = add %h3, %h : (i16, i16) -> i16
  %h = add %h, %a : (i16, i16) -> i16
  %h4 = add %h, %h : (i16, i16) -> i16
  %h = add %h4, %h : (i16, i16) -> i16
  %h = add %h, %k : (i16, i16) -> i16
  ret %h
}
define @main() -> i16 {
^start:
  %r = call @f(-16657, 23161, 3, @g) : (i16, i16, i16, i16) -> i16
  ret %r
}
)";
  constexpr std::string_view caller = R"(main:    SUBSP   6,i
         LDWA    0x5A79,i
         STWA    0,s
         LDWA    3,i
         STWA    2,s
         LDWA    g,i
         STWA    4,s
         LDWA    0xBEEF,i
         CALL    f
         ADDSP   6,i
         RET
g:       .BLOCK  2
)";
  check_random_assignments(il, caller);

  // A call with one constant argument and a read result selects LDWA, CALL and STWA. A call with neither selects only
  // CALL.
  ssa::Module module;
  support::SourceFileTable sources;
  const ssa::Function &fn = parse_function(R"(define @f(%n: i16) -> i16 {
^start:
  %r = call @f(7) : (i16) -> i16
  call @f() : () -> i16
  ret %r
}
)",
                                           module, sources);
  SelectorFixture fixture(fn, module);
  const ralloc::RegisterAssignment assignment = in_memory(fn);
  const backend::pep10::FrameLayout frame = frame_of(fn, module, assignment);
  backend::pep10::InstructionSelector selector(fixture.info(frame, assignment), fixture.streamer);
  CHECK(selector.size_in_bytes({fn.start(), 0}) == 9);
  CHECK(selector.size_in_bytes({fn.start(), 0}) == 9);
  CHECK(selector.size_in_bytes({fn.start(), 1}) == 3);
  CHECK(fixture.ctx.lines().empty());
}

TEST_CASE("Pep/10 record argument selection", "[scope:core][scope:core.compile][kind:int][arch:pep10]") {
  // @f calls itself %n levels deep. Each level overwrites its copies of %s and %t, then reads both after its calls, so
  // a missing copy changes the result. The first call passes %s itself, and %u through a pointer with an unknown base.
  // The second passes %s through such a pointer, and %t itself. Each term of %h has a different weight, so a swapped
  // value changes the result.
  constexpr std::string_view il = R"(!five = { [5 x i8] }
!pair = { i16, i16 }
define @f(%a: i16, %s: i16 {byval = !five}, %t: i16 {byval = !pair}, %n: i16) -> i16 {
^start:
  %u = alloc 4 {align = 2} : (i16) -> i16
  %s0 = load.u8 %s : (i16) -> i16
  %s4p = add %s, 4 : (i16, i16) -> i16
  %s4 = load.u8 %s4p : (i16) -> i16
  %t0 = load %t : (i16) -> i16
  %t2p = add %t, 2 : (i16, i16) -> i16
  %t2 = load %t2p : (i16) -> i16
  %g1 = add %s0, %s0 : (i16, i16) -> i16
  %h = add %g1, %s0 : (i16, i16) -> i16
  %h = add %h, %s4 : (i16, i16) -> i16
  %g2 = add %h, %h : (i16, i16) -> i16
  %h = add %g2, %h : (i16, i16) -> i16
  %h = add %h, %t0 : (i16, i16) -> i16
  %g3 = add %h, %h : (i16, i16) -> i16
  %h = add %g3, %h : (i16, i16) -> i16
  %h = add %h, %t2 : (i16, i16) -> i16
  %g4 = add %h, %h : (i16, i16) -> i16
  %h = add %g4, %h : (i16, i16) -> i16
  %h = add %h, %a : (i16, i16) -> i16
  store.i8 %n, %s : (i16, i16) -> ()
  store.i8 %a, %s4p : (i16, i16) -> ()
  store %n, %t : (i16, i16) -> ()
  brif cmp.eq %n, 0 : (i16, i16), ^base, ^recurse

^base:
  ret %h

^recurse:
  store %a, %u : (i16, i16) -> ()
  %u2 = add %u, 2 : (i16, i16) -> i16
  store %h, %u2 : (i16, i16) -> ()
  %zero = sub %a, %a : (i16, i16) -> i16
  %ps = add %s, %zero : (i16, i16) -> i16
  %pu = add %u, %zero : (i16, i16) -> i16
  %m = sub %n, 1 : (i16, i16) -> i16
  %k = add %a, %n : (i16, i16) -> i16
  %r = call @f(%k, %s, %pu, %m) : (i16, i16 {byval = !five}, i16 {byval = !pair}, i16) -> i16
  %q = call @f(%k, %ps, %t, 0) : (i16, i16 {byval = !five}, i16 {byval = !pair}, i16) -> i16
  %s1 = load.u8 %s : (i16) -> i16
  %t1 = load %t : (i16) -> i16
  %u0 = load %u : (i16) -> i16
  %g5 = add %h, %h : (i16, i16) -> i16
  %h = add %g5, %h : (i16, i16) -> i16
  %h = add %h, %r : (i16, i16) -> i16
  %g6 = add %h, %h : (i16, i16) -> i16
  %h = add %g6, %h : (i16, i16) -> i16
  %h = add %h, %q : (i16, i16) -> i16
  %g7 = add %h, %h : (i16, i16) -> i16
  %h = add %g7, %h : (i16, i16) -> i16
  %h = add %h, %s1 : (i16, i16) -> i16
  %g8 = add %h, %h : (i16, i16) -> i16
  %h = add %g8, %h : (i16, i16) -> i16
  %h = add %h, %t1 : (i16, i16) -> i16
  %g9 = add %h, %h : (i16, i16) -> i16
  %h = add %g9, %h : (i16, i16) -> i16
  %h = add %h, %u0 : (i16, i16) -> i16
  %g10 = add %h, %h : (i16, i16) -> i16
  %h = add %g10, %h : (i16, i16) -> i16
  %h = add %h, %k : (i16, i16) -> i16
  ret %h
}
define @main() -> i16 {
^start:
  %s = alloc 5 {align = 2} : (i16) -> i16
  %t = alloc 4 {align = 2} : (i16) -> i16
  store 258, %s : (i16, i16) -> ()
  %s2 = add %s, 2 : (i16, i16) -> i16
  store 772, %s2 : (i16, i16) -> ()
  %s4 = add %s, 4 : (i16, i16) -> i16
  store.i8 5, %s4 : (i16, i16) -> ()
  store 1543, %t : (i16, i16) -> ()
  %t2 = add %t, 2 : (i16, i16) -> i16
  store 2057, %t2 : (i16, i16) -> ()
  %r = call @f(-16657, %s, %t, 3) : (i16, i16 {byval = !five}, i16 {byval = !pair}, i16) -> i16
  ret %r
}
)";
  // The argument area holds %s in three words, %t in two and %n in one. The bytes of %s are 1 through 5, and those of
  // %t 6 through 9.
  constexpr std::string_view caller = R"(main:    SUBSP   12,i
         LDWA    0x0102,i
         STWA    0,s
         LDWA    0x0304,i
         STWA    2,s
         LDWA    0x0500,i
         STWA    4,s
         LDWA    0x0607,i
         STWA    6,s
         LDWA    0x0809,i
         STWA    8,s
         LDWA    3,i
         STWA    10,s
         LDWA    0xBEEF,i
         CALL    f
         ADDSP   12,i
         RET
)";
  check_random_assignments(il, caller);
}

TEST_CASE("Pep/10 record result selection", "[scope:core][scope:core.compile][kind:int][arch:pep10]") {
  // @f calls itself %n levels deep and returns a 5-byte record. It passes the first call's result to the second call,
  // and reads both results after that call, so each needs its own memory. The third call discards its result, so only
  // its store into %w matters. The call of @g takes no record, so only its result makes us save the register holding
  // its argument. At the last level @f returns %out, and at the others a pointer to %out with an unknown base. Each
  // term of %h has a different weight, so a swapped value changes the result.
  constexpr std::string_view il = R"(!five = { [5 x i8] }
!pair = { i16, i16 }
define @f(%a: i16, %s: i16 {byval = !five}, %p: i16, %n: i16) -> !five {
^start:
  %out = alloc 5 {align = 2} : (i16) -> i16
  %w = alloc 2 {align = 2} : (i16) -> i16
  store %a, %p : (i16, i16) -> ()
  %s0 = load %s : (i16) -> i16
  %s2p = add %s, 2 : (i16, i16) -> i16
  %s2 = load %s2p : (i16) -> i16
  %s4p = add %s, 4 : (i16, i16) -> i16
  %s4 = load.u8 %s4p : (i16) -> i16
  brif cmp.eq %n, 0 : (i16, i16), ^base, ^recurse

^base:
  %b0 = add %s2, %a : (i16, i16) -> i16
  store %b0, %out : (i16, i16) -> ()
  %o2 = add %out, 2 : (i16, i16) -> i16
  store %s0, %o2 : (i16, i16) -> ()
  %b4 = add %s4, %a : (i16, i16) -> i16
  %o4 = add %out, 4 : (i16, i16) -> i16
  store.i8 %b4, %o4 : (i16, i16) -> ()
  ret %out

^recurse:
  %m = sub %n, 1 : (i16, i16) -> i16
  %k = add %a, %n : (i16, i16) -> i16
  %d = add %k, %s0 : (i16, i16) -> i16
  %r = call @f(%k, %s, %w, %m) : (i16, i16 {byval = !five}, i16, i16) -> !five
  %q = call @f(%a, %r, %w, %m) : (i16, i16 {byval = !five}, i16, i16) -> !five
  call @f(%d, %s, %w, 0) : (i16, i16 {byval = !five}, i16, i16) -> !five
  %e = add %a, %m : (i16, i16) -> i16
  %v = call @g(%e) : (i16) -> !pair
  %v0 = load %v : (i16) -> i16
  %v2p = add %v, 2 : (i16, i16) -> i16
  %v2 = load %v2p : (i16) -> i16
  %r0 = load %r : (i16) -> i16
  %r2p = add %r, 2 : (i16, i16) -> i16
  %r2 = load %r2p : (i16) -> i16
  %r4p = add %r, 4 : (i16, i16) -> i16
  %r4 = load.u8 %r4p : (i16) -> i16
  %q0 = load %q : (i16) -> i16
  %q2p = add %q, 2 : (i16, i16) -> i16
  %q2 = load %q2p : (i16) -> i16
  %q4p = add %q, 4 : (i16, i16) -> i16
  %q4 = load.u8 %q4p : (i16) -> i16
  %w0 = load %w : (i16) -> i16
  %g1 = add %r0, %r0 : (i16, i16) -> i16
  %h = add %g1, %r0 : (i16, i16) -> i16
  %h = add %h, %r2 : (i16, i16) -> i16
  %g2 = add %h, %h : (i16, i16) -> i16
  %h = add %g2, %h : (i16, i16) -> i16
  %h = add %h, %r4 : (i16, i16) -> i16
  %g3 = add %h, %h : (i16, i16) -> i16
  %h = add %g3, %h : (i16, i16) -> i16
  %h = add %h, %q0 : (i16, i16) -> i16
  %g4 = add %h, %h : (i16, i16) -> i16
  %h = add %g4, %h : (i16, i16) -> i16
  %h = add %h, %q2 : (i16, i16) -> i16
  %g5 = add %h, %h : (i16, i16) -> i16
  %h = add %g5, %h : (i16, i16) -> i16
  %h = add %h, %q4 : (i16, i16) -> i16
  %g6 = add %h, %h : (i16, i16) -> i16
  %h = add %g6, %h : (i16, i16) -> i16
  %h = add %h, %w0 : (i16, i16) -> i16
  %g7 = add %h, %h : (i16, i16) -> i16
  %h = add %g7, %h : (i16, i16) -> i16
  %h = add %h, %v0 : (i16, i16) -> i16
  %g8 = add %h, %h : (i16, i16) -> i16
  %h = add %g8, %h : (i16, i16) -> i16
  %h = add %h, %v2 : (i16, i16) -> i16
  store %h, %out : (i16, i16) -> ()
  %x = add %q0, %k : (i16, i16) -> i16
  %x = add %x, %d : (i16, i16) -> i16
  %p2 = add %out, 2 : (i16, i16) -> i16
  store %x, %p2 : (i16, i16) -> ()
  %y = add %r4, %n : (i16, i16) -> i16
  %p4 = add %out, 4 : (i16, i16) -> i16
  store.i8 %y, %p4 : (i16, i16) -> ()
  %zero = sub %a, %a : (i16, i16) -> i16
  %pout = add %out, %zero : (i16, i16) -> i16
  ret %pout
}
define @g(%a: i16) -> !pair {
^start:
  %out = alloc 4 {align = 2} : (i16) -> i16
  store %a, %out : (i16, i16) -> ()
  %b = add %a, %a : (i16, i16) -> i16
  %o2 = add %out, 2 : (i16, i16) -> i16
  store %b, %o2 : (i16, i16) -> ()
  ret %out
}
define @main() -> i16 {
^start:
  %s = alloc 5 {align = 2} : (i16) -> i16
  %w = alloc 2 {align = 2} : (i16) -> i16
  store 258, %s : (i16, i16) -> ()
  %s2 = add %s, 2 : (i16, i16) -> i16
  store 772, %s2 : (i16, i16) -> ()
  %s4 = add %s, 4 : (i16, i16) -> i16
  store.i8 5, %s4 : (i16, i16) -> ()
  %r = call @f(7, %s, %w, 2) : (i16, i16 {byval = !five}, i16, i16) -> !five
  %r0 = load %r : (i16) -> i16
  %r2p = add %r, 2 : (i16, i16) -> i16
  %r2 = load %r2p : (i16) -> i16
  %r4p = add %r, 4 : (i16, i16) -> i16
  %r4 = load.u8 %r4p : (i16) -> i16
  %w0 = load %w : (i16) -> i16
  %h = add %r4, %r4 : (i16, i16) -> i16
  %h = add %h, %r0 : (i16, i16) -> i16
  %h = add %h, %h : (i16, i16) -> i16
  %h = add %h, %r2 : (i16, i16) -> i16
  %h = add %h, %h : (i16, i16) -> i16
  %h = add %h, %w0 : (i16, i16) -> i16
  ret %h
}
)";
  // The argument area takes 12 bytes, followed by the result's 6 and %w's 2. Return 8 * byte 4 + 4 * word 0 + 2 * word
  // 2 of the result, plus %w, in A. g implements @g.
  constexpr std::string_view caller = R"(main:    SUBSP   20,i
         MOVSPA
         ADDA    12,i
         STWA    0,s
         LDWA    0x0102,i
         STWA    2,s
         LDWA    0x0304,i
         STWA    4,s
         LDWA    0x0500,i
         STWA    6,s
         MOVSPA
         ADDA    18,i
         STWA    8,s
         LDWA    2,i
         STWA    10,s
         LDWA    7,i
         CALL    f
         LDWA    15,s
         ANDA    0x00FF,i
         ASLA
         ADDA    12,s
         ASLA
         ADDA    14,s
         ASLA
         ADDA    18,s
         ADDSP   20,i
         RET
g:       STWA    2,sf
         ASLA
         LDWX    2,i
         STWA    2,sfx
         RET
)";
  check_random_assignments(il, caller);
}

TEST_CASE("Pep/10 indirect call selection", "[scope:core][scope:core.compile][kind:int][arch:pep10]") {
  // @f calls @g and @h through pointers loaded from a table, @r through the parameter %p, and @k through a pointer with
  // an unknown base. @h returns 2 * %a + %b, so passing %h as %a and subtracting %h twice from the result leaves %v2,
  // which holds no address. The call of %k passes nothing, so it reserves only the scratch word. @f discards the second
  // result of %p, whose memory lies below the scratch word. Each term of %s has a different weight.
  constexpr std::string_view il = R"(!pair = { i16, i16 }
@table = constant <{ i16 @g, i16 @h }>
define @f(%x: i16, %p: i16) -> i16 {
^start:
  %g = load @table : (i16) -> i16
  %second = add @table, 2 : (i16, i16) -> i16
  %h = load %second : (i16) -> i16
  %zero = sub %x, %x : (i16, i16) -> i16
  %k = add @k, %zero : (i16, i16) -> i16
  %m = add %x, 5 : (i16, i16) -> i16
  %v1 = call %g(%x, %m) : (i16, i16) -> i16
  %v2 = call %g(%x, %v1) : (i16, i16) -> i16
  %v3 = call %h(%h, %v2) : (i16, i16) -> i16
  %v4 = call %k() : () -> i16
  %r = call %p(%v4) : (i16) -> !pair
  call %p(%m) : (i16) -> !pair
  %r0 = load %r : (i16) -> i16
  %r2p = add %r, 2 : (i16, i16) -> i16
  %r2 = load %r2p : (i16) -> i16
  %d = sub %v3, %h : (i16, i16) -> i16
  %d = sub %d, %h : (i16, i16) -> i16
  %t1 = add %v1, %v1 : (i16, i16) -> i16
  %s = add %t1, %v1 : (i16, i16) -> i16
  %s = add %s, %v2 : (i16, i16) -> i16
  %t2 = add %s, %s : (i16, i16) -> i16
  %s = add %t2, %s : (i16, i16) -> i16
  %s = add %s, %d : (i16, i16) -> i16
  %t3 = add %s, %s : (i16, i16) -> i16
  %s = add %t3, %s : (i16, i16) -> i16
  %s = add %s, %r0 : (i16, i16) -> i16
  %t4 = add %s, %s : (i16, i16) -> i16
  %s = add %t4, %s : (i16, i16) -> i16
  %s = add %s, %r2 : (i16, i16) -> i16
  %t5 = add %s, %s : (i16, i16) -> i16
  %s = add %t5, %s : (i16, i16) -> i16
  %s = add %s, %m : (i16, i16) -> i16
  ret %s
}
define @g(%a: i16, %b: i16) -> i16 {
^start:
  %d = sub %a, %b : (i16, i16) -> i16
  ret %d
}
define @h(%a: i16, %b: i16) -> i16 {
^start:
  %t = add %a, %a : (i16, i16) -> i16
  %u = add %t, %b : (i16, i16) -> i16
  ret %u
}
define @k() -> i16 {
^start:
  ret 1000
}
define @r(%a: i16) -> !pair {
^start:
  %out = alloc 4 {align = 2} : (i16) -> i16
  store %a, %out : (i16, i16) -> ()
  %o2 = add %out, 2 : (i16, i16) -> i16
  store 7, %o2 : (i16, i16) -> ()
  ret %out
}
define @main() -> i16 {
^start:
  %v = call @f(300, @r) : (i16, i16) -> i16
  ret %v
}
)";
  constexpr std::string_view caller = R"(main:    SUBSP   2,i
         LDWA    r,i
         STWA    0,s
         LDWA    300,i
         CALL    f
         ADDSP   2,i
         RET
table:   .WORD   g
         .WORD   h
g:       SUBA    2,s
         RET
h:       ASLA
         ADDA    2,s
         RET
k:       LDWA    1000,i
         RET
r:       STWA    2,sf
         LDWX    2,i
         LDWA    7,i
         STWA    2,sfx
         RET
)";
  check_random_assignments(il, caller);
}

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
