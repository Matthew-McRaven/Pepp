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
 *
 * Portions of this file are derived from slimcc under the MIT License.
 *
 * Copyright (c) 2019 Rui Ueyama
 * Copyright (c) 2023-2026 Hsiang-Ying Fu
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */

#include "core/langs/c/pp/token_util.hpp"
#include "core/langs/c/pp/output.hpp"
#include "fmt/format.h"

namespace pepp::tc::c {

using lex::TokenCategory;

std::string_view copy_to_arena(bts::ObjectArena &arena, std::string_view text) {
  const auto copy = arena.copy_array(std::span(text.data(), text.size()));
  return {copy.data(), copy.size()};
}

const Token &eof_token() {
  static const Token eof = [] {
    Token tok;
    tok.category = TokenCategory::Eof;
    tok.set_flag(lex::TokenFlag::AtBol);
    return tok;
  }();
  return eof;
}

const Token &token_at(std::span<const Token> tokens, std::size_t i) {
  return i < tokens.size() ? tokens[i] : eof_token();
}

BalancedPrefix scan_balanced_prefix(std::span<const Token> tokens, CommaHandling commas) {
  std::size_t depth = 0;
  for (std::size_t i = 0; i < tokens.size(); ++i) {
    const Token &tok = tokens[i];
    if (tok.is_punct(Punct::LParen)) ++depth;
    else if (tok.is_punct(Punct::RParen)) {
      if (depth == 0) return {tokens.first(i), BalancedStop::RParen};
      --depth;
    } else if (depth == 0 && commas == CommaHandling::Stop && tok.is_punct(Punct::Comma)) {
      return {tokens.first(i), BalancedStop::Comma};
    }
  }
  return {tokens, BalancedStop::Exhausted};
}

void set_replacement_site(Token &tok, const Token &replaced, ExpansionID expansion) {
  tok.location = replaced.location;
  tok.set_flag(lex::TokenFlag::AtBol, replaced.at_bol());
  tok.set_flag(lex::TokenFlag::HasSpace, replaced.has_space());
  tok.expansion = expansion;
}

Token *make_synthetic_int(bts::ObjectArena &arena, const Token &replaced, i64 value) {
  auto *tok = arena.make<Token>();
  tok->category = lex::category_of(CCategory::PPNum);
  tok->text = copy_to_arena(arena, fmt::to_string(value));
  set_replacement_site(*tok, replaced, replaced.expansion);
  return tok;
}

Token *make_synthetic_punct(bts::ObjectArena &arena, const Token &replaced, Punct punct) {
  auto *tok = arena.make<Token>();
  tok->category = TokenCategory::Punct;
  tok->set_subcategory(punct);
  tok->text = to_string(punct);
  set_replacement_site(*tok, replaced, replaced.expansion);
  return tok;
}

Token *make_synthetic_string(bts::ObjectArena &arena, const Token &replaced, std::string_view text) {
  auto *tok = arena.make<Token>();
  tok->category = TokenCategory::String;
  tok->set_subcategory(LiteralEncoding::None);
  tok->text = copy_to_arena(arena, quote_string(text));
  tok->decoded_str = copy_to_arena(arena, text);
  set_replacement_site(*tok, replaced, replaced.expansion);
  return tok;
}

} // namespace pepp::tc::c
