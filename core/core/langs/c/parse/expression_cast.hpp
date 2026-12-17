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

// <cast-expression> ::= <unary-expression> | '(' <type-name> ')' <cast-expression> (C23 6.5.4)
// Read a unary expression, or a parenthesized type name followed by a cast expression, as a cast to that type. A '{'
// after the type name starts a compound literal instead (C23 6.5.2.5p1). A cast groups to the right. Return InvalidCast
// at the '(' if the cast rules reject the conversion. Any other error comes from reading the type name or an operand.
// The buffer must hold a consumed token, as for read_primary_expression.
std::expected<Expression, ParseError> read_cast_expression(ParserTokens &tokens, CompileContext &ctx,
                                                           ScopedSymbolTable &symbols);

} // namespace pepp::tc::c
