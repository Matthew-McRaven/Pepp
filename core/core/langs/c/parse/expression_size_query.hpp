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
#include "core/langs/c/ast/expression.hpp"
#include "core/langs/c/context.hpp"
#include "core/langs/c/parse/parser_error.hpp"
#include "core/langs/c/parse/parser_tokens.hpp"
#include "core/langs/c/parse/scope.hpp"

namespace pepp::tc::c {

// Returns true if the token is 'sizeof' or 'alignof'.
bool is_size_query(const Token &token, const CompileContext &ctx);

// ('sizeof' | 'alignof') '(' <type-name> ')' | 'sizeof' <unary-expression> (C23 6.5.3.4)
// Read a size query, an rvalue of type size_t sited at the keyword. 'sizeof' keeps the operand's own type, so an array
// operand yields the size of the whole array. Return InvalidSizeOperand if the operand is a function or an incomplete
// type, and ExpectedTypeName if 'alignof' has no parenthesized type name. Any other error comes from reading the type
// name or the operand. The next token must be the keyword.
std::expected<Expression, ParseError> read_size_query_expression(ParserTokens &tokens, CompileContext &ctx,
                                                                 ScopedSymbolTable &symbols);

} // namespace pepp::tc::c
