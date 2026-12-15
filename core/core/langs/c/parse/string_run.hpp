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
#include <string_view>
#include "core/langs/c/context.hpp"
#include "core/langs/c/parse/parser_error.hpp"
#include "core/langs/c/parse/parser_tokens.hpp"
#include "core/langs/c/source_site.hpp"
#include "core/langs/c/types/builtin.hpp"

namespace pepp::tc::c {

// The result of joining adjacent string literals, before it becomes an expression.
struct StringRun {
  // As StringLiteral::bytes.
  std::string_view bytes;
  LiteralEncoding encoding;
  // The location of the first literal.
  SourceSite site;
};

// Returns the type of a code unit of a string literal (C23 6.4.5p6) or of a prefixed character constant.
const BuiltinType *code_unit_type(LiteralEncoding encoding, const BuiltinTypes &types);

// Returns true if the next token is a string literal without a preprocessing diagnostic.
bool next_is_string(ParserTokens &tokens);

// <string> ::= <string-literal>+ (C23 6.4.5)
// Consume the adjacent string literals starting at the next token, including literals from different macro expansions,
// and return them. Consume all of them even if their prefixes conflict. `next_is_string` must hold. The tokens and the
// returned array live until the short arena resets.
std::span<Token *const> read_string_literals(ParserTokens &tokens, CompileContext &ctx);

// Concatenate the literals and append a zero code unit. A literal without a prefix takes the prefix of the others.
// Return MixedStringPrefixes at the first prefixed literal whose prefix differs from an earlier one (C23 6.4.5p2), or
// UnconvertibleString at a literal the joined prefix cannot encode. Must have at least one literal.
std::expected<StringRun, ParseError> join_string_literals(std::span<Token *const> literals, CompileContext &ctx);

// Return the errors of `join_string_literals` without keeping the joined bytes.
std::expected<void, ParseError> check_string_literals(std::span<Token *const> literals, CompileContext &ctx);

// Read and concatenate the literals starting at the next token. `next_is_string` must hold.
std::expected<StringRun, ParseError> read_string_run(ParserTokens &tokens, CompileContext &ctx);

// Copy the source text of the literals into the long arena, separated by single spaces, and return a view of the copy.
std::string_view joined_source_text(std::span<Token *const> literals, CompileContext &ctx);

} // namespace pepp::tc::c
