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

#include <bitset>
#include <span>
#include <vector>
#include "core/compile/ir_ssa/analysis/function_analyses.hpp"
#include "core/compile/pass.hpp"

namespace pepp::tc::observe {
struct PassLog;
}

namespace pepp::tc::ssa {

// A pass accepts and returns the IL forms in its row of pass_contracts.cpp, and verify() must accept its input and
// output. A pass given a PassContext adds to its own counters.

enum class IlForm {
  // Verified IL that may assign a temporary more than once.
  General,
  SSA,
  SSADominanceBroken,
  // Three-address code. Only the start block has parameters, and a temporary may be assigned more than once.
  TAC,
  Count,
};

// Returns the output form of each scheduled pass. The input form describes the module at run 0.
// Throws std::invalid_argument for an invalid sequence.
std::vector<IlForm> check_pass_pipeline(std::span<const Pass> passes, const observe::PassLog &log,
                                        IlForm input_form = IlForm::General);

// Returns the analyses preserved by the pass in every function. Throws std::out_of_range for Pass::Count.
std::bitset<analysis_count> preserved_analyses(Pass pass);
// Returns true if the pass may add undef to a function that had none. Throws std::out_of_range for Pass::Count.
bool may_introduce_undef(Pass pass);

} // namespace pepp::tc::ssa
