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

#include "core/langs/c/pp/preprocessor.hpp"
#include <utility>
#include "fmt/format.h"

namespace pepp::tc::c {
namespace {
using lex::TokenCategory;
} // namespace

Token *Preprocessor::expand_builtin(Builtin builtin, Token *tok) {
  const Token *site = tok->origin ? tok->origin : tok;
  switch (builtin) {
  case Builtin::File: {
    const auto id = site->display_file ? site->display_file : site->location.file;
    return make_synthetic_string(_ctx.short_arena(), tok, id ? _ctx.sources().name(id) : "<stdin>");
  }
  case Builtin::Line: return make_synthetic_int(_ctx.short_arena(), tok, site->display_line);
  case Builtin::Counter: return make_synthetic_int(_ctx.short_arena(), tok, _ctx.next_counter());
  case Builtin::BaseFile: return make_synthetic_string(_ctx.short_arena(), tok, _base_file);
  case Builtin::IncludeLevel: return make_synthetic_int(_ctx.short_arena(), tok, _includes.depth);
  // Fix __DATE__ and __TIME__ to the Unix epoch so that output is reproducible.
  case Builtin::Date: return make_synthetic_string(_ctx.short_arena(), tok, "Jan  1 1970");
  case Builtin::Time: return make_synthetic_string(_ctx.short_arena(), tok, "00:00:00");
  case Builtin::HasInclude: return has_include(collect_operand(tok), false);
  case Builtin::HasIncludeNext: return has_include(collect_operand(tok), true);
  case Builtin::HasFeature: {
    tok = collect_operand(tok);
    // No attribute or built-in function is supported yet, so __has_attribute, __has_c_attribute, and __has_builtin
    // report 0 for any operand.
    return make_synthetic_int(_ctx.short_arena(), tok, 0);
  }
  case Builtin::None: break;
  }
  std::unreachable();
}

Token *Preprocessor::collect_operand(Token *tok) {
  TokenList list;
  list.push_back(clone_token(_ctx.short_arena(), tok));
  if (peek()->is_punct(Punct::LParen)) {
    int depth = 0;
    do {
      Token *t = pull();
      if (t->category == TokenCategory::Eof) {
        unpull(t);
        break;
      }
      list.push_back(t);
      if (t->is_punct(Punct::LParen)) ++depth;
      else if (t->is_punct(Punct::RParen)) --depth;
    } while (depth > 0);
  }
  return list.end_with(new_eof(_ctx.short_arena(), tok));
}

Token *Preprocessor::has_include(Token *tok, bool is_next) {
  Token *t = tok->next;
  if (!t->is_punct(Punct::LParen)) {
    _ctx.report(tok->location, Severity::Error, fmt::format("expected '(' after {}", tok->text));
    return make_synthetic_int(_ctx.short_arena(), tok, 0);
  }
  t = t->next;
  HeaderName header;
  if (t->category == TokenCategory::String || t->is_punct(Punct::LAngle) ||
      (t->category == TokenCategory::Invalid && t->text.starts_with('"'))) {
    header = read_include_header(t);
    t = header.next;
  } else {
    // Expand a computed operand up to its closing parenthesis.
    TokenList operand;
    for (int depth = 0; t->category != TokenCategory::Eof && (depth > 0 || !t->is_punct(Punct::RParen)); t = t->next) {
      if (t->is_punct(Punct::LParen)) ++depth;
      else if (t->is_punct(Punct::RParen)) --depth;
      operand.push_back(clone_token(_ctx.short_arena(), t));
    }
    header = read_include_header(expand_tokens(operand.end_with(new_eof(_ctx.short_arena(), t))));
  }
  if (t->is_punct(Punct::RParen)) {
    t = t->next;
  } else {
    _ctx.report(tok->location, Severity::Error, fmt::format("expected ')' after {} operand", tok->text));
  }
  const Token *site = tok->origin ? tok->origin : tok;
  const bool found = header.path && resolve_header(*header.path, header.is_angled, site->location.file, is_next);
  return make_synthetic_int(_ctx.short_arena(), tok, found ? 1 : 0);
}

} // namespace pepp::tc::c
