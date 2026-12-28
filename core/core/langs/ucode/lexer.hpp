/*
 * Copyright (c) 2025-2026 J. Stanley Warford, Matthew McRaven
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
#include "core/compile/lex/lexer_base.hpp"
#include "core/langs/ucode/tokens.hpp"

namespace pep::ucode {

class MicroLexer : public pepp::tc::lex::LexerWithArena<MicroToken> {
public:
  explicit MicroLexer(pepp::tc::support::SeekableData &&data);
  // Returns the next token, valid until release_tokens() frees it.
  MicroToken *next_token();

private:
  // Lexes the next token without storing it, leaving storage to next_token().
  MicroToken lex_token();
  MicroToken lex_integer(pepp::tc::support::Location start, std::string_view rest) noexcept;
};

} // namespace pep::ucode
