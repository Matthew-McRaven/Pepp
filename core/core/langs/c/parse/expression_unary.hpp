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

// Read a postfix expression, a size query (see read_size_query_expression), an address-of or indirection expression
// (see read_address_expression), a prefix increment or decrement (see read_prefix_increment), or a unary expression
// prefixed by '+', '-', '~' or '!' (C23 6.5.3.3) and followed by a cast expression. Return InvalidOperand at an
// operator that rejects its operand, and NotAssignable at a '++' or '--' whose operand is not a modifiable lvalue. Any
// other error comes from reading an operand or a size query. The buffer must hold a consumed token, as for
// read_primary_expression.
std::expected<Expression, ParseError> read_unary_expression(ParserTokens &tokens, CompileContext &ctx,
                                                            ScopedSymbolTable &symbols);

} // namespace pepp::tc::c
