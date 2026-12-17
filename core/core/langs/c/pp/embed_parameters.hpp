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

// The parsed parameters of one #embed directive.
struct EmbedParameters {
  // The limit clause with its parentheses, or nothing if the parameter is absent. Valid while the cursor's tokens live.
  std::optional<std::span<Token>> limit;
};

// <embed-parameter-sequence> ::= <pp-parameter>*  (C23 6.10)
// Reads the parameters to the end of the line. Rejects an unknown or repeated name, a limit without '(' or ')', and
// 'defined' in a limit (C23 6.10.3.2p2).
std::expected<EmbedParameters, PPError> read_embed_parameters(SpanCursor &cursor);

} // namespace pepp::tc::c
