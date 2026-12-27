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
#include <optional>
#include <span>
#include "core/langs/c/lex/token.hpp"
#include "core/langs/c/pp/error.hpp"
#include "core/langs/c/pp/span_cursor.hpp"

namespace pepp::tc::c {

// The value of a has_embed expression, also the value of the matching __STDC_EMBED_*__ macro (C23 6.10.1p7).
enum class EmbedResult : u8 { NotFound, Found, Empty };

// The parsed parameters of one #embed directive.
struct EmbedParameters {
  // Each field holds the parameter's clause with its parentheses, and is nothing if the parameter is absent. The
  // spans are valid only while the cursor's tokens live.
  std::optional<std::span<Token>> limit;
  std::optional<std::span<Token>> prefix;
  std::optional<std::span<Token>> suffix;
  std::optional<std::span<Token>> if_empty;
};

// Returns the tokens inside a clause. The clause must include its parentheses.
inline std::span<Token> between_parentheses(std::span<Token> clause) { return clause.subspan(1, clause.size() - 2); }

// <embed-parameter-sequence> ::= <pp-parameter>*  (C23 6.10)
// Reads the parameters to the end of the line. Rejects an unknown or repeated name, a parameter whose clause lacks '('
// or its matching ')', and 'defined' in a limit (C23 6.10.3.2p2).
std::expected<EmbedParameters, PPError> read_embed_parameters(SpanCursor &cursor);

} // namespace pepp::tc::c
