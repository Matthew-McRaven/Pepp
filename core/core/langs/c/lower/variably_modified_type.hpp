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
#include "core/langs/c/types/type_table.hpp"

namespace pepp::tc::c {

// Evaluates the typeof operand, if any, then each unevaluated size expression of the type (C23 6.7.2.5p4, 6.7.6.2p5).
void lower_variably_modified_type(FunctionState &state, TypeRef type, const Expression *typeof_operand = nullptr);

// Returns the size in bytes of the type, as a size_t. Callers must pass a complete object type.
tac::Ref lower_type_size(FunctionState &state, TypeRef type);

// Returns the size of a variable length array operand of 'sizeof' after evaluating the operand (C23 6.5.3.4p2).
tac::Ref lower_variable_sizeof(FunctionState &state, const SizeofAlignofExpression &expression);

} // namespace pepp::tc::c
