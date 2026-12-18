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
// gives it a slot and stores the received value there. Returns the signature type of the parameter, or Unimplemented if
// its type has no value class.
std::expected<ssa::AbiParam, Unimplemented> lower_parameter(FunctionState &state, const Parameter &parameter);

// Gives each object declared in a block a slot, and stores its initializer, or undef if it has none (C23 6.7.10p11).
// Skips a function declaration. Returns Unimplemented for an object with static or thread storage duration, for a
// braced initializer, and for a type with no value class.
std::expected<void, Unimplemented> lower_local_declaration(FunctionState &state, const Declaration &declaration);

} // namespace pepp::tc::c
