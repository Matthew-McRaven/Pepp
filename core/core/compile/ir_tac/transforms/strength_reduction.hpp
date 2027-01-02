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
#pragma once

#include "core/compile/ir_tac/function.hpp"
#include "core/compile/ir_tac/tac_counters.hpp"

namespace pepp::tc::tac {

class PassContext;
struct Module;

enum class StrengthReductionCounter : u32 {
  // The sum of the counters below.
  StrengthReductions = first_pass_counter,
  // Includes remainders, and divisors of 1.
  Pow2DivisionsExpanded,
  Pow2MulsShifted,
  MulsDecomposed,
  RemaindersDecomposed,
  // Loads and exts that became zero-extensions or copies.
  DemandedBitsSimplified,
  Count,
};

inline constexpr auto strength_reduction_counter_names = pass_counter_names<StrengthReductionCounter>(
    "strength_reductions", "pow2_divisions_expanded", "pow2_muls_shifted", "muls_decomposed", "remainders_decomposed",
    "demanded_bits_simplified");

// Rewrites mul by a constant as shifts, adds and subs, and div and rem by powers of two as cheaper instructions.
// Rewrites loads and exts as zero-extensions or copies where only their low bits matter, after LLVM's InstCombine.
// Computes any other rem from an earlier quotient in its block, after LLVM's DivRemPairs, if the mul by the divisor
// becomes shifts.
void strength_reduction(Function &fn, const Module &module, PassContext &context);

} // namespace pepp::tc::tac
