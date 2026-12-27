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
#include "core/langs/c/ast/statement.hpp"
#include "core/langs/c/lower/function_state.hpp"

namespace pepp::tc::c {

// Places the instructions of the statement, and a terminator if it ends the current block. Returns Unimplemented for a
// statement not lowered yet.
std::expected<void, Unimplemented> lower_statement(FunctionState &state, const Statement &statement);

std::expected<void, Unimplemented> lower_compound_statement(FunctionState &state, const CompoundStatement &compound);

} // namespace pepp::tc::c
