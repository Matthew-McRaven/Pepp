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
#include "core/langs/c/ast/expression.hpp"
#include "core/langs/c/lower/function_state.hpp"

namespace pepp::tc::c {

// Returns the null Ref.
tac::Ref lower_va_start(FunctionState &state, const VaStartExpression &start);

// Appends a read of the next unnamed argument. Returns its value, or its address for a record.
tac::Ref lower_va_arg(FunctionState &state, const Expression &expression, const VaArgExpression &fetch);

// Lowers the operand only for its side effects, since no target keeps state to release. Returns the null Ref.
tac::Ref lower_va_end(FunctionState &state, const VaEndExpression &end);

// Appends a copy of a va_list, and returns the null Ref.
tac::Ref lower_va_copy(FunctionState &state, const VaCopyExpression &copy);

} // namespace pepp::tc::c
