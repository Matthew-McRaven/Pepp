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
#include <memory>
#include "core/compile/ir_ssa/function.hpp"
#include "core/langs/c/ast/translation_unit.hpp"
#include "core/langs/c/lower/function_state.hpp"
#include "core/langs/c/lower/module_state.hpp"

namespace pepp::tc::c {

// Returns the IL for a function definition, or Unimplemented for a construct not lowered yet. Callers must pass a
// function Declaration with a body, and must record its symbol in the ModuleState first. Throws std::logic_error if
// the function fails ssa::verify().
std::expected<std::unique_ptr<ssa::Function>, Unimplemented>
lower_function(ModuleState &module_state, const Declaration &declaration);

} // namespace pepp::tc::c
