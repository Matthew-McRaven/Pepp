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
#include <algorithm>
#include "core/langs/c/pp/output.hpp"
#include "fmt/format.h"

namespace pepp::tc::c {

using lex::TokenCategory;

std::string_view copy_to_arena(bts::ObjectArena &arena, std::string_view text) {
  auto *mem = static_cast<char *>(arena.allocate(text.size(), 1));
  std::ranges::copy(text, mem);
  return {mem, text.size()};
}

TokenList empty_list(CompileContext &ctx) {
  Token *eof = ctx.arena().make<Token>();
  eof->category = TokenCategory::Eof;
  eof->set_flag(lex::TokenFlag::AtBol);
  return {eof, nullptr};
}

Token *clone_token(CompileContext &ctx, const Token *tok) {
  auto *copy = ctx.arena().make<Token>(*tok);
  copy->next = nullptr;
  return copy;
}

Token *clone_list(CompileContext &ctx, const Token *tok, const Token *end) {
  TokenList out;
  for (const Token *t = tok; t && t != end && t->category != TokenCategory::Eof; t = t->next)
    out.push_back(clone_token(ctx, t));
  return out.end_with(new_eof(ctx, tok));
}

Token *make_synthetic_int(CompileContext &ctx, const Token *origin, i64 value) {
  auto *tok = ctx.arena().make<Token>();
  tok->category = lex::category_of(CCategory::PPNum);
  tok->text = copy_to_arena(ctx.arena(), fmt::to_string(value));
  tok->location = origin->location;
  tok->display_line = origin->display_line;
  tok->display_file = origin->display_file;
  tok->set_flag(lex::TokenFlag::AtBol, origin->at_bol());
  tok->set_flag(lex::TokenFlag::HasSpace, origin->has_space());
  tok->origin = const_cast<Token *>(origin);
  return tok;
}

Token *make_synthetic_string(CompileContext &ctx, const Token *origin, std::string_view text) {
  auto *tok = ctx.arena().make<Token>();
  tok->category = TokenCategory::String;
  tok->set_subcategory(LiteralEncoding::None);
  tok->text = copy_to_arena(ctx.arena(), quote_string(text));
  tok->decoded_str = copy_to_arena(ctx.arena(), text);
  tok->location = origin->location;
  tok->display_line = origin->display_line;
  tok->display_file = origin->display_file;
  tok->set_flag(lex::TokenFlag::AtBol, origin->at_bol());
  tok->set_flag(lex::TokenFlag::HasSpace, origin->has_space());
  tok->origin = const_cast<Token *>(origin);
  return tok;
}

Token *new_eof(CompileContext &ctx, const Token *origin) {
  auto *eof = ctx.arena().make<Token>();
  eof->category = TokenCategory::Eof;
  eof->set_flag(lex::TokenFlag::AtBol);
  if (origin) {
    eof->location = origin->location;
    eof->display_line = origin->display_line;
    eof->display_file = origin->display_file;
  }
  return eof;
}

Token *skip_line(Token *tok) {
  while (tok && tok->category != TokenCategory::Eof && !tok->at_bol()) tok = tok->next;
  return tok;
}

CopiedLine copy_line(CompileContext &ctx, Token *tok) {
  TokenList out;
  while (tok && tok->category != TokenCategory::Eof && !tok->at_bol()) {
    out.push_back(clone_token(ctx, tok));
    tok = tok->next;
  }
  return {out.end_with(new_eof(ctx, tok)), tok};
}

} // namespace pepp::tc::c
