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
#include <variant>
#include "core/langs/c/ast/expression.hpp"
#include "core/langs/c/context.hpp"
#include "core/langs/c/parse/parser_error.hpp"
#include "core/langs/c/parse/parser_tokens.hpp"
#include "core/langs/c/parse/scope.hpp"
#include "core/langs/c/types/type_info.hpp"

namespace pepp::tc::c {

// '(' <type-name> ')' [<braced-initializer>] (C23 6.5.2.5p1)
// Returns the type name if no '{' follows it, otherwise the postfix expression starting with the compound literal. The
// grammar omits storage-class specifiers. The next token must be the '(' accepted by starts_parenthesized_type_name.
std::expected<std::variant<QualifiedType, Expression>, ParseError>
read_type_name_or_compound_literal(ParserTokens &tokens, CompileContext &ctx, ScopedSymbolTable &symbols);

} // namespace pepp::tc::c
