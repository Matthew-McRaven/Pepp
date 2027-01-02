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

#include "core/langs/c/ast/translation_unit.hpp"
#include "core/langs/c/lower/function_state.hpp"
#include "core/langs/c/types/layout.hpp"

namespace pepp::tc::c {

// Appends a temporary for the parameter to the entry block, which must be the current block. Gives a named parameter a
// slot. Throws std::logic_error if the type is neither a record nor of a value class.
void lower_parameter(FunctionState &state, const Parameter &parameter);

// Evaluates the sizes in a parameter's type (C23 6.9.1p10). Callers must first lower every parameter.
void lower_parameter_type(FunctionState &state, const Parameter &parameter);

// Returns a new stack slot. Uses the stricter of the layout's alignment and the given one.
StackSlot create_slot(FunctionState &state, bts::StringID name, const ObjectLayout &layout, u32 alignment);

// Returns the address of a new slot for an unnamed object, which the caller must fill.
tac::Ref create_temporary(FunctionState &state, TypeRef type);

// Returns a slot for the record of a parameter or rvalue. Copies an over-aligned record into a new slot, and otherwise
// reuses its memory.
StackSlot align_record(FunctionState &state, bts::StringID name, tac::Ref address, TypeRef type, SourceSite site);

// Returns the address of the object designated by a compound literal. Callers must pass a CompoundLiteral expression.
tac::Ref lower_compound_literal(FunctionState &state, const Expression &expression);

// Evaluates the sizes in the declared type, then gives an automatic object a slot and stores any initializer.
void lower_local_declaration(FunctionState &state, const Declaration &declaration);

} // namespace pepp::tc::c
