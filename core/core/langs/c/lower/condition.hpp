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

#include "core/compile/ir_tac/ref.hpp"
#include "core/compile/ir_tac/terminator.hpp"
#include "core/langs/c/ast/expression.hpp"
#include "core/langs/c/lower/function_state.hpp"

namespace pepp::tc::c {

// Returns the Ref of a condition, folding an arithmetic constant expression of integer type (C23 6.6p10).
tac::Ref lower_condition_value(FunctionState &state, const Expression &condition);

// Ends the current block with branches to the first block if the integer or pointer expression compares unequal to 0,
// otherwise to the second. Computes no 0 or 1 for '!', '&&', '||' and '?:'.
void lower_condition(FunctionState &state, const Expression &condition, const tac::BlockCall &on_true,
                     const tac::BlockCall &on_false);

// Returns the Ref of the int 1 or 0 yielded by '&&' or '||' (C23 6.5.13p3, 6.5.14p3). The join block becomes current.
// Callers must pass a '&&' or '||' expression.
tac::Ref lower_logical_operator(FunctionState &state, const Expression &expression);

// Returns the Ref of a join block parameter holding the second operand of a '?:' if the first compares unequal to 0,
// otherwise the third (C23 6.5.15p5), or the null Ref for void operands. The join block becomes current.
tac::Ref lower_conditional_operator(FunctionState &state, const Expression &expression,
                                    const ConditionalExpression &conditional);

} // namespace pepp::tc::c
