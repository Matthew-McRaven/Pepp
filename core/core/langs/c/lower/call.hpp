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
#include "core/compile/ir_ssa/ref.hpp"
#include "core/langs/c/ast/expression.hpp"
#include "core/langs/c/lower/function_state.hpp"

namespace pepp::tc::c {

// Places a Call of the function pointed to by the callee (C23 6.5.2.2p5), and returns the Ref holding its result, or
// the null Ref if the function returns void. For a record result, the Ref holds the address of the record. The Call
// passes a record argument by its address. Returns Unimplemented for a function with no fixed prototype and for a
// parameter or result that arrange_free_function_type rejects.
std::expected<ssa::Ref, Unimplemented> lower_call(FunctionState &state, const Expression &expression,
                                                  const CallExpression &call);

} // namespace pepp::tc::c
