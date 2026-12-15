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

// Return the object or function pointed to by the operand (C23 6.5.3.2p4), sited at the operator. Return InvalidOperand
// at the operator unless the operand has pointer type after decay (C23 6.5.3.2p2).
std::expected<Expression, ParseError> apply_indirection(const Token &op, const Expression &operand,
                                                        CompileContext &ctx);

// ('&' | '*') <cast-expression> (C23 6.5.3.2)
// Read an address-of or indirection expression, sited at the operator. '&' yields an rvalue pointer to the operand,
// which must be a function designator, an lvalue, or the result of '*'. '*' yields the object or function pointed to by
// its operand, which must have pointer type after array and function decay. Return InvalidOperand at the operator if it
// rejects its operand. Any other error comes from reading the operand. The next token must be the '&' or '*'.
std::expected<Expression, ParseError> read_address_expression(ParserTokens &tokens, CompileContext &ctx,
                                                              ScopedSymbolTable &symbols);

} // namespace pepp::tc::c
