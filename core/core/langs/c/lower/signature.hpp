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
#include <vector>
#include "core/compile/ir_ssa/signature.hpp"
#include "core/langs/c/lower/function_state.hpp"
#include "core/langs/c/lower/module_state.hpp"
#include "core/langs/c/source_site.hpp"
#include "core/langs/c/types/type_info.hpp"

namespace pepp::tc::c {

// The signature of a function.
struct FunctionInfo {
  std::vector<ssa::AbiParam> params;
  ssa::AbiParam result;
};

// Returns the signature shared by a call and a definition of a function of the type, after arrangeFreeFunctionType in
// Clang. A record result becomes a pointer to its bytes, and a record parameter becomes a StructArgument. Returns
// Unimplemented, located at the given source site, for a parameter or result with no value class and for a record whose
// IL type get_or_create_record_type rejects.
std::expected<FunctionInfo, Unimplemented> arrange_free_function_type(ModuleState &state, const FunctionType &type,
                                                                      SourceSite site);

} // namespace pepp::tc::c
