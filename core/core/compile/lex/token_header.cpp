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
#include "core/compile/lex/token_header.hpp"
#include "fmt/format.h"

std::string pepp::tc::lex::token_repr(const TokenHeader &tok) {
  switch (tok.category) {
  case TokenCategory::Eof: return "Eof()";
  case TokenCategory::Newline: return "Newline()";
  case TokenCategory::Identifier: return fmt::format("Identifier({})", tok.text);
  case TokenCategory::Punctuator: return fmt::format("Punctuator({})", tok.text);
  case TokenCategory::CharacterConstant: return fmt::format("CharacterConstant({})", tok.text);
  case TokenCategory::StringLiteral: return fmt::format("StringLiteral({})", tok.text);
  case TokenCategory::ExpressionPlaceholder: return fmt::format("ExpressionPlaceholder({})", tok.text);
  default: return fmt::format("Invalid({})", tok.text);
  }
}
