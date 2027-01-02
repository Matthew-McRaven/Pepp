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
#include "core/langs/asmb/parse/token.hpp"
#include <fmt/format.h>

std::string pepp::tc::asmb::token_repr(const Token &tok) {
  switch (tok.category) {
  case lex::category_of(Category::Directive): return fmt::format("Directive({})", tok.text);
  case lex::TokenCategory::Comment: return fmt::format("Comment({})", tok.text);
  case lex::TokenCategory::IntegerConstant:
    if (tok.radix() == bits::Radix::Hexadecimal) return fmt::format("IntegerConstant(0x{:X})", tok.value);
    return fmt::format("IntegerConstant({})", tok.value);
  case lex::category_of(Category::SymbolDeclaration): return fmt::format("SymbolDeclaration({})", tok.text);
  case lex::category_of(Category::MacroArgument): return fmt::format("MacroArgument({})", tok.text);
  default: return lex::token_repr(tok);
  }
}
