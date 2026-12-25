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

#include <expected>
#include "core/compile/ir_ssa/jump.hpp"
#include "core/compile/ir_ssa/ref.hpp"
#include "core/langs/c/ast/expression.hpp"
#include "core/langs/c/lower/function_state.hpp"

namespace pepp::tc::c {

// Ends the current block with a jump to the first target if the integer or pointer expression compares unequal to 0,
// otherwise to the second. Branches on '!', '&&', '||' and '?:' without computing a 0 or 1. Returns Unimplemented for a
// construct not lowered yet.
std::expected<void, Unimplemented> lower_condition(FunctionState &state, const Expression &condition,
                                                   const ssa::BlockCall &on_true, const ssa::BlockCall &on_false);

// Returns the Ref of the int 1 or 0 that '&&' or '||' yields for integer or pointer operands (C23 6.5.13p3,
// 6.5.14p3). The expression must be a '&&' or '||'. Leaves the join block current. Returns Unimplemented for a
// construct not lowered yet.
std::expected<ssa::Ref, Unimplemented> lower_logical_operator(FunctionState &state, const Expression &expression);

// Returns the Ref of a join block parameter holding the second operand of a '?:' if the first compares unequal to 0,
// otherwise the third (C23 6.5.15p5). The join block becomes current. Returns Unimplemented unless the result is an
// integer or pointer (e.g., a void result).
std::expected<ssa::Ref, Unimplemented> lower_conditional_operator(FunctionState &state, const Expression &expression,
                                                                  const ConditionalExpression &conditional);

} // namespace pepp::tc::c
