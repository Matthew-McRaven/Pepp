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

#include "core/compile/ir_ssa/module.hpp"
#include "core/langs/c/ast/translation_unit.hpp"
#include "core/langs/c/context.hpp"

namespace pepp::tc::c {

// Appends the IL of each function definition in the unit to the Module, and sets the Module's layout from the context.
// Each construct rejected by lowering for now gets an error in the context's diagnostics, and its function is omitted.
// Callers must pass a unit parsed without errors. The Module keeps no pointer into the context or unit.
void lower_to_ssa(CompileContext &ctx, const TranslationUnit &unit, ssa::Module &module);

} // namespace pepp::tc::c
