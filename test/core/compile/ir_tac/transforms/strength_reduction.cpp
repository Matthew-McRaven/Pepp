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

#include "core/compile/ir_tac/transforms/strength_reduction.hpp"
#include <catch/catch.hpp>
#include "../run_pass.hpp"

using namespace pepp::tc::tac;

namespace {
// Fails unless the counters match and sum to the total, so list every nonzero counter.
void check_counters(const pepp::tc::remarks::FunctionRecord &record,
                    std::initializer_list<std::pair<StrengthReductionCounter, u64>> expected) {
  u64 sum = 0;
  for (const auto &[counter, value] : expected) {
    CAPTURE(pass_counter_name(strength_reduction_counter_names, std::to_underlying(counter)));
    CHECK(counter_value(record, counter) == value);
    sum += value;
  }
  CHECK(counter_value(record, StrengthReductionCounter::StrengthReductions) == sum);
}
} // namespace

TEST_CASE("IL strength reduction", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  const auto record = run_case_function("strength_reduction", "f");
  check_counters(record, {{StrengthReductionCounter::Pow2DivisionsExpanded, 8},
                          {StrengthReductionCounter::Pow2MulsShifted, 3},
                          {StrengthReductionCounter::MulsDecomposed, 3},
                          {StrengthReductionCounter::RemaindersDecomposed, 1}});

  const auto compared = run_case_function("strength_reduction", "g");
  check_counters(compared, {{StrengthReductionCounter::DemandedBitsSimplified, 5}});
}

TEST_CASE("IL strength reduction of a RISC-V mul", "[scope:core][scope:core.compile][kind:unit][arch:rv]") {
  using namespace bits;
  using enum riscv::Extensions;
  // Each name gives the number of adds computing the product.
  constexpr std::string_view text = R"(target rv32
define @f(%a: i32, %b: i64) -> i32 {
^start:
  %one = mul %a, 5 : (i32, i32) -> i32
  %fifteen = mul %a, 1431655765 : (i32, i32) -> i32
  %wide_one = mul %b, 5 : (i64, i64) -> i64
  %wide_three = mul %b, 85 : (i64, i64) -> i64
  %wide_four = mul %b, 341 : (i64, i64) -> i64
  ret %a
}
)";
  for (const auto &[extensions, decomposed] : {std::pair{I, 4_u64}, std::pair{I | Zmmul, 2_u64}}) {
    Module module;
    pepp::tc::support::SourceFileTable sources;
    parse_module(text, module, sources);
    module.subtarget.extensions = extensions;
    const auto log = run_module_pass(module, sources, pepp::tc::Pass::StrengthReduction, TACForm::SSA);
    check_counters(log.runs.back().functions[0], {{StrengthReductionCounter::MulsDecomposed, decomposed}});
  }
}
