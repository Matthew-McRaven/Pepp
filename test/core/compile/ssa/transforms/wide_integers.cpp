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

#include "core/compile/ir_ssa/transforms/wide_integers.hpp"
#include <catch/catch.hpp>
#include <stdexcept>
#include <utility>
#include "../parse_function.hpp"
#include "../run_pass.hpp"
#include "core/compile/ir_ssa/analysis/il_counters.hpp"
#include "core/compile/ir_ssa/pass_context.hpp"
#include "core/compile/ir_ssa/transforms/libcalls.hpp"
#include "core/compile/ir_ssa/verifier.hpp"
#include "core/compile/observe/pass_log.hpp"

namespace {
using namespace pepp::tc::ssa;

bool is_wide(const Function &fn, Ref ref) {
  if (!ref.is_tmp()) return false;
  return is_wide(fn.tmps[ref.index].cls);
}

// Returns true if any parameter, operand, result or jump argument of the function is wider than 16 bits.
bool uses_wide(const Function &fn) {
  for (const Block *block : fn.blocks) {
    for (const TmpID id : block->params)
      if (is_wide(fn, Ref::tmp(id))) return true;
    for (const Ins &ins : block->ins) {
      if (is_wide(fn, ins.to) || is_wide(fn, ins.args[0]) || is_wide(fn, ins.args[1])) return true;
      if (ins.op.op == Op::Call)
        for (const Ref arg : fn.calls[ins.args[1].index].args)
          if (is_wide(fn, arg)) return true;
    }
    if (is_wide(fn, block->jump.arg)) return true;
    for (const BlockCall &target : block->jump.successors())
      for (const Ref arg : target.args)
        if (is_wide(fn, arg)) return true;
  }
  return false;
}

// Returns the log record of the module's only function, including the counters and remarks in the context. Call after
// running the pass.
pepp::tc::observe::FunctionRecord record_pass(PassContext &context, pepp::tc::Pass pass, const Module &module) {
  pepp::tc::observe::PassLog log;
  record_run(log, pass, module);
  context.finish_pass(log.runs.back(), module);
  REQUIRE(log.runs.back().functions.size() == 1);
  return std::move(log.runs.back().functions[0]);
}
} // namespace

TEST_CASE("IL wide integer expansion", "[scope:core][scope:core.compile][kind:unit][arch:*][!throws]") {
  SECTION("an addition carries between words") {
    Module module;
    pepp::tc::support::SourceFileTable sources;
    Function &fn = parse_function(R"(define @f(%a: i32, %b: i32) -> i32 {
^start:
  %r = add %a, %b : (i32, i32) -> i32
  ret %r
}
)",
                                  module, sources);
    PassContext context(sources);
    context.start_pass(pepp::tc::Pass::ExpandWideIntegers);
    expand_wide_integers(module, &context);
    CHECK(verify(fn, module).empty());
    CHECK(!uses_wide(fn));
    const auto record = record_pass(context, pepp::tc::Pass::ExpandWideIntegers, module);
    CHECK(counter_value(record, WideIntegerCounter::TmpsSplit) == 3);
    CHECK(counter_value(record, WideIntegerCounter::InstructionsSplit) == 1);
    // A pointer for the result, then the words of each parameter. The result moves to memory.
    CHECK(fn.signature.params.size() == 5);
    CHECK(fn.signature.result.type.bits == 0);
    CHECK(fn.start()->params.size() == 5);
    // Two words and a carry take four instructions, and the result's words go to the pointer in three.
    CHECK(fn.start()->ins.size() == 7);
  }

  SECTION("every operation leaves only 16-bit values") {
    Module module;
    pepp::tc::support::SourceFileTable sources;
    pepp::tc::DiagnosticTable diag;
    parse(diag, module, sources, R"(declare @g(i32, i16) -> i32

define @f(%a: i32, %b: i64, %p: i16) -> i32 {
^start:
  %sum = add %a, 7 : (i32, i32) -> i32
  %diff = sub %sum, %a : (i32, i32) -> i32
  %neg = neg %diff : (i32) -> i32
  %mix = xor %neg, %sum : (i32, i32) -> i32
  %and = and %mix, 65535 : (i32, i32) -> i32
  %left = shl %and, 3 : (i32, i16) -> i32
  %right = sar %left, 20 : (i32, i16) -> i32
  %logical = shr %right, 16 : (i32, i16) -> i32
  %lt = cmp.slt %a, %logical : (i32, i32) -> i16
  %ule = cmp.ule %a, %logical : (i32, i32) -> i32
  %eq = cmp.eq %a, 100000 : (i32, i32) -> i32
  %small = trunc %b : (i64) -> i32
  %low = trunc %small : (i32) -> i16
  %wide = ext.s16 %low : (i16) -> i32
  %byte = load.s8 %p : (i16) -> i32
  %whole = load %p : (i16) -> i32
  store %whole, %p : (i32, i16) -> ()
  %res = call @g(%wide, 5) : (i32, i16) -> i32
  brif %lt, ^loop(%res, %ule), ^done(%byte)

^loop(%acc: i32, %flag: i32):
  %acc2 = add %acc, %flag : (i32, i32) -> i32
  brif %flag, ^loop(%acc2, %eq), ^done(%acc2)

^done(%r: i32):
  ret %r
}
)");
    REQUIRE(diag.count() == 0);
    REQUIRE(module.functions.size() == 1);
    Function &fn = *module.functions[0];
    expand_wide_integers(module);
    CHECK(verify(fn, module).empty());
    CHECK(!uses_wide(fn));
    // The declaration takes the words of its parameter and returns through a pointer.
    CHECK(module.declarations[0].signature.params.size() == 4);
    CHECK(module.declarations[0].signature.result.type.bits == 0);
  }

  SECTION("a multiplication must be a call first") {
    const auto parse_multiplication = [](Module &module, pepp::tc::support::SourceFileTable &sources) {
      parse_function(R"(define @f(%a: i32) -> i32 {
^start:
  %r = mul %a, %a : (i32, i32) -> i32
  ret %r
}
)",
                     module, sources);
    };
    pepp::tc::support::SourceFileTable sources;
    Module direct;
    parse_multiplication(direct, sources);
    CHECK_THROWS_AS(expand_wide_integers(direct), std::runtime_error);

    Module through_call;
    parse_multiplication(through_call, sources);
    expand_libcalls(through_call);
    expand_wide_integers(through_call);
    CHECK(!uses_wide(*through_call.functions[0]));
    CHECK(verify(*through_call.functions[0], through_call).empty());
  }
}
