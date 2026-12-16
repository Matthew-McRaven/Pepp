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

// Return the rvalue of a binary operator applied to two operands, sited at the operator token. Decay each operand, then
// convert each to the operand types chosen for the operator. If '==' or '!=' compares a nullptr_t operand with a null
// pointer constant (C23 6.5.9p2), keep each operand's type. Return InvalidOperands at the token if the operator rejects
// the operands.
std::expected<Expression, ParseError> apply_binary_operator(expr::BinaryOp op, const Token &token,
                                                            const Expression &lhs, const Expression &rhs,
                                                            CompileContext &ctx);

// <logical-OR-expression> ::= <cast-expression> (<binary-operator> <cast-expression>)* (C23 6.5.5 to 6.5.14)
// <binary-operator> ::= '*' | '/' | '%' | '+' | '-' | '<<' | '>>' | '<' | '>' | '<=' | '>=' | '==' | '!=' | '&' | '^'
//     | '|' | '&&' | '||'
// Returns the expression, grouping operators by precedence. The buffer must hold a consumed token, as for
// read_primary_expression.
std::expected<Expression, ParseError> read_binary_expression(ParserTokens &tokens, CompileContext &ctx,
                                                             ScopedSymbolTable &symbols);

} // namespace pepp::tc::c
