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
#include <optional>
#include "core/langs/c/lex/token.hpp"
#include "core/langs/expr/tree.hpp"

namespace pepp::tc::c {

// Returns true if the token is a '++' or '--'.
bool is_increment_op(const Token &token) noexcept;
// Returns the unary operator for a token such as '~', or nullopt for any other token.
std::optional<expr::UnaryOp> unary_op_of(const Token &token) noexcept;
// Returns the binary operator for a token such as '<<', or nullopt for any other token. Rank the result with
// expr::precedence.
std::optional<expr::BinaryOp> binary_op_of(const Token &token) noexcept;
// Returns true if the token is '=' or a compound assignment operator such as '+='.
bool is_assignment_op(const Token &token) noexcept;
// Returns the binary operator applied by a compound assignment token (e.g., '+' for '+='), or nullopt for '=' and any
// other token.
std::optional<expr::BinaryOp> compound_op_of(const Token &token) noexcept;

} // namespace pepp::tc::c
