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
#include <span>
#include <variant>
#include "core/compile/target/data_layout.hpp"
#include "core/langs/c/ast/expression.hpp"
#include "core/langs/c/parse/parser_error.hpp"
#include "core/langs/c/parse/parser_state.hpp"
#include "core/langs/c/parse/parser_tokens.hpp"
#include "core/langs/c/parse/scope.hpp"

namespace pepp::tc::c {

// An alignment specifier before evaluation.
struct AlignmentSpecifier {
  Token keyword;
  std::variant<QualifiedType, Expression> operand;
};

// <alignment-specifier> ::= 'alignas' '(' <type-name> ')' | 'alignas' '(' <constant-expression> ')' (C23 6.7.5p1)
// Return the specifier. Callers must consume the 'alignas' or '_Alignas' first and pass its token.
std::expected<AlignmentSpecifier, ParseError> parse_alignment_specifier(ParserState &parser, const Token &keyword);

// Returns the strictest alignment in bytes, or 0 if no operand is nonzero (C23 6.7.5p7). Rejects an operand that is
// not a valid alignment.
std::expected<u8, ParseError> select_alignment(std::span<const AlignmentSpecifier> specifiers,
                                               const DataLayout &layout);

} // namespace pepp::tc::c
