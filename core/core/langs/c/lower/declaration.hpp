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
#include "core/langs/c/ast/translation_unit.hpp"
#include "core/langs/c/lower/function_state.hpp"

namespace pepp::tc::c {

// Appends a temporary for the parameter to the start block, which must be the current block. If the parameter is named,
// gives it a slot: the temporary itself for a record, otherwise a new alloc holding a store of the temporary. Throws
// std::logic_error if the type is neither a record nor of a value class.
void lower_parameter(FunctionState &state, const Parameter &parameter);

// Returns the address of the object designated by a compound literal, after EmitCompoundLiteralLValue in Clang. An
// automatic literal gets a new slot. A static or thread literal becomes a data object. Callers must pass a
// CompoundLiteral expression. Returns Unimplemented for an initializer rejected by a local declaration or, for a static
// or thread literal, by a file-scope definition.
std::expected<ssa::Ref, Unimplemented> lower_compound_literal(FunctionState &state, const Expression &expression);

// Gives each object declared in a block a slot, and stores its initializer, or undef if it has none (C23 6.7.10p11).
// Skips a function declaration. Returns Unimplemented for an object with static or thread storage duration, for a
// braced initializer of a scalar with elements, and for a type with no value class.
std::expected<void, Unimplemented> lower_local_declaration(FunctionState &state, const Declaration &declaration);

} // namespace pepp::tc::c
