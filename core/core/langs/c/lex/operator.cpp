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
#include "core/langs/c/lex/operator.hpp"

namespace pepp::tc::c {

bool is_increment_op(const Token &token) noexcept {
  return token.is_punct(Punct::Plus2) || token.is_punct(Punct::Minus2);
}

std::optional<expr::UnaryOp> unary_op_of(const Token &token) noexcept {
  if (token.category != lex::TokenCategory::Punct) return std::nullopt;
  else return expr::unary_op(to_string(token.punct()));
}

std::optional<expr::BinaryOp> binary_op_of(const Token &token) noexcept {
  if (token.category != lex::TokenCategory::Punct) return std::nullopt;
  else return expr::binary_op(to_string(token.punct()));
}

bool is_assignment_op(const Token &token) noexcept {
  if (token.category != lex::TokenCategory::Punct) return false;
  switch (token.punct()) {
  case Punct::Eq: [[fallthrough]];
  case Punct::StarEq: [[fallthrough]];
  case Punct::SlashEq: [[fallthrough]];
  case Punct::PercentEq: [[fallthrough]];
  case Punct::PlusEq: [[fallthrough]];
  case Punct::MinusEq: [[fallthrough]];
  case Punct::LAngle2Eq: [[fallthrough]];
  case Punct::RAngle2Eq: [[fallthrough]];
  case Punct::AmpEq: [[fallthrough]];
  case Punct::CaretEq: [[fallthrough]];
  case Punct::PipeEq: return true;
  default: return false;
  }
}

std::optional<expr::BinaryOp> compound_op_of(const Token &token) noexcept {
  if (!is_assignment_op(token) || token.is_punct(Punct::Eq)) return std::nullopt;
  const auto text = to_string(token.punct());
  return expr::binary_op(text.substr(0, text.size() - 1));
}

} // namespace pepp::tc::c
