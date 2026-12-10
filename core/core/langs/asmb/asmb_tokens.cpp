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
#include "core/langs/asmb/asmb_tokens.hpp"
#include <fmt/format.h>

std::string pepp::tc::lex::token_repr(const AsmbToken &tok) {
  switch (tok.category) {
  case TokenCategory::Eof: return "EoF()";
  case TokenCategory::Newline: return "Empty()";
  case TokenCategory::Ident: return fmt::format("Identifier({})", tok.text);
  case TokenCategory::Directive: return fmt::format("DotCommand({})", tok.text);
  case TokenCategory::Punct: return fmt::format("Literal({})", tok.text);
  case TokenCategory::Comment: return fmt::format("InlineComment({})", tok.text);
  case TokenCategory::Char: return fmt::format("CharacterConstant({})", tok.text);
  case TokenCategory::String: return fmt::format("StringConstant({})", tok.text);
  case TokenCategory::Int:
    if (tok.radix() == Radix::Hexadecimal) return fmt::format("Integer(0x{:X})", tok.value);
    return fmt::format("Integer({})", tok.value);
  case TokenCategory::Custom:
    switch (tok.subcategory<AsmbCustom>()) {
    case AsmbCustom::SymbolDeclaration: return fmt::format("Symbol({})", tok.text);
    case AsmbCustom::MacroArgument: return fmt::format("MacroPlaceholder({})", tok.text);
    case AsmbCustom::Expression: return fmt::format("ParsedExpression({})", tok.text);
    }
    break;
  default: break;
  }
  return fmt::format("Invalid({})", tok.text);
}
