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
#include "core/langs/expr/operators.hpp"

namespace pepp::tc::c {

bool is_increment_op(const Token &token) noexcept {
  return token.is_punct(Punct::Plus2) || token.is_punct(Punct::Minus2);
}

bool is_assignment_op(const Token &token) noexcept {
  return token.is_punct(Punct::Eq) || expr::compound_op_of(token).has_value();
}

} // namespace pepp::tc::c
