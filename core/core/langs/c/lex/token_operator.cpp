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
#include "core/langs/c/lex/token_operator.hpp"
#include "core/langs/expr/lexer.hpp"

namespace pepp::tc::c {

bool is_increment_op(const Token &token) noexcept {
  return token.is_punct(Punct::Plus2) || token.is_punct(Punct::Minus2);
}

std::optional<expr::UnaryOp> unary_op_of(const Token &token) noexcept {
  if (token.category != lex::TokenCategory::Punctuator) return std::nullopt;
  else return expr::unary_op(token.punct());
}

std::optional<expr::BinaryOp> binary_op_of(const Token &token) noexcept {
  if (token.category != lex::TokenCategory::Punctuator) return std::nullopt;
  else return expr::binary_op(token.punct());
}

bool is_assignment_op(const Token &token) noexcept {
  return token.is_punct(Punct::Eq) || compound_op_of(token).has_value();
}

std::optional<expr::BinaryOp> compound_op_of(const Token &token) noexcept {
  using enum expr::BinaryOp;
  if (token.category != lex::TokenCategory::Punctuator) return std::nullopt;
  switch (token.punct()) {
  case Punct::StarEq: return Multiply;
  case Punct::SlashEq: return Divide;
  case Punct::PercentEq: return Modulo;
  case Punct::PlusEq: return Add;
  case Punct::MinusEq: return Subtract;
  case Punct::LAngle2Eq: return ShiftLeft;
  case Punct::RAngle2Eq: return ShiftRight;
  case Punct::AmpEq: return BitAnd;
  case Punct::CaretEq: return BitXor;
  case Punct::PipeEq: return BitOr;
  default: return std::nullopt;
  }
}

} // namespace pepp::tc::c
