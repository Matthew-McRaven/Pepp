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

#include <optional>
#include "core/compile/lex/token_buffer.hpp"
#include "core/langs/c/pp/preproc.hpp"

namespace pepp::tc::c {

using ParserTokens = lex::TokenBuffer<Token, Preprocessor>;

// Pass only expanded tokens, since keywords may be macro names.
inline std::optional<Keyword> keyword_at(const Token &token, const CompileContext &ctx) {
  if (token.category != lex::TokenCategory::Ident) return std::nullopt;
  else return ctx.keywords().classify(token.ident_id(), ctx.options());
}

} // namespace pepp::tc::c
