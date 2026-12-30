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

#include <span>
#include <vector>
#include "core/compile/ir_tac/signature.hpp"
#include "core/langs/c/ast/expression.hpp"
#include "core/langs/c/lower/lower_error.hpp"
#include "core/langs/c/lower/module_state.hpp"
#include "core/langs/c/source_site.hpp"
#include "core/langs/c/types/type_table.hpp"

namespace pepp::tc::c {

// The signature of a function.
struct FunctionInfo {
  std::vector<tac::AbiParam> params;
  tac::AbiParam result;
  bool variadic = false;
  // As in tac::Signature.
  u32 unnamed_params = 0;
};

// Returns the signature of a function of the type, without parameters for unnamed arguments.
FunctionInfo arrange_free_function_type(ModuleState &state, const FunctionType &type, SourceSite site);

// Returns the signature of a call to a function of the type, with one parameter for each argument.
FunctionInfo arrange_free_function_call(ModuleState &state, const FunctionType &type,
                                        std::span<const Expression *const> arguments, SourceSite site);

} // namespace pepp::tc::c
