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

// Read an integer constant, character constant, identifier, or parenthesized expression as a primary expression
// (C23 6.5.1p1). Consume an identifier even if it is undeclared or a typedef name, since recovery would start a new
// declaration at a typedef name. Leave any other token unconsumed for recovery. Reject a type name in parentheses,
// since casts are not read yet. The buffer must hold a consumed token, since the error for missing input lies just
// past it.
std::expected<Expression, ParseError> read_primary_expression(ParserTokens &tokens, CompileContext &ctx,
                                                              const ScopedSymbolTable &symbols);

} // namespace pepp::tc::c
