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
#include <charconv>
#include <utility>
#include "core/langs/c/pp/if_expr.hpp"
#include "core/langs/c/pp/predicates.hpp"
#include "fmt/format.h"

namespace pepp::tc::c {
using lex::TokenCategory;

Preprocessor::Preprocessor(CompileContext &ctx)
    : _ctx(ctx), _lexer(ctx), _subst(ctx, _lexer, [this](Token *tok) { return expand_tokens(tok); }) {
  init_predefined_macros();
}

TokenList Preprocessor::preprocess(support::SourceFileID file_id) {
  _base_file = std::string(_ctx.sources().name(file_id));
  _includes.depth = 0;
  _line_map = {};
  _conditionals = {};

  auto raw = _lexer.tokenize(file_id);
  TokenList out = preprocess_tokens(raw.head);
  if (_conditionals.depth() != 0) _ctx.report({file_id, {}}, Severity::Error, "unterminated conditional directive");
  return out;
}

TokenList Preprocessor::preprocess_file(std::string_view path) {
  const std::string normalized = VirtualFS::normalize_path(path);
  auto id = load_file(normalized);
  if (!id) {
    _ctx.report({}, Severity::Error, fmt::format("cannot open source file '{}'", path));
    return empty_list(_ctx.short_arena());
  }
  return preprocess(id);
}

TokenList Preprocessor::preprocess_string(std::string name, std::string contents) {
  auto id = _ctx.sources().find_or_add(std::move(name));
  if (!_ctx.sources().set_contents(id, contents)) {
    _ctx.report({}, Severity::Error, fmt::format("source '{}' was already read", _ctx.sources().name(id)));
    return empty_list(_ctx.short_arena());
  }
  return preprocess(id);
}

bool Preprocessor::eval_const_expr(Token *line) { return evaluate_if(_ctx, read_const_expr(line)) != 0; }

Token *Preprocessor::read_const_expr(Token *tok) {
  TokenList out;
  for (; tok && tok->category != TokenCategory::Eof; _macros.unlock_at(tok)) {
    if (Token *next = expand_macro(tok)) {
      tok = next;
      continue;
    }

    if (is_ident(tok, "defined")) {
      Token *start = tok;
      Token *t = tok->next;
      const bool has_paren = t->is_punct(Punct::LParen);
      if (has_paren) t = t->next;
      bool def = false;
      if (t->category == TokenCategory::Ident) {
        def = is_defined(t->text);
        t = t->next;
      } else {
        _ctx.report(start->location, Severity::Error, "expected macro name after 'defined'");
      }
      if (has_paren) {
        if (t->is_punct(Punct::RParen)) t = t->next;
        else _ctx.report(start->location, Severity::Error, "expected ')' after defined(macro)");
      }
      // The operand may hold the stop token of an expansion that produced defined.
      _macros.unlock_until(start, t);
      out.push_back(make_synthetic_int(_ctx.short_arena(), start, def ? 1 : 0));
      tok = t;
      continue;
    }

    out.push_back(tok);
    tok = tok->next;
  }
  return out.end_with(tok ? tok : new_eof(_ctx.short_arena(), nullptr));
}

Token *Preprocessor::run_line(Token *tok) {
  // The directive's own tokens keep their physical line.
  const u32 next_line = tok->display_line + 1;
  const auto [copied, next] = copy_line(_ctx.short_arena(), tok);
  Token *line = expand_tokens(copied);
  if (!line || !line->is_category(CCategory::PPNum)) {
    _ctx.report(tok->location, Severity::Error, "expected line number in #line directive");
    return next;
  }
  // The line number is a decimal digit sequence, even with a leading 0.
  u32 value = 0;
  const auto [end, err] = std::from_chars(line->text.data(), line->text.data() + line->text.size(), value);
  if (err != std::errc{} || end != line->text.data() + line->text.size() || value > 2147483647) {
    _ctx.report(line->location, Severity::Error, "invalid line number in #line directive");
    return next;
  }
  _line_map.delta = static_cast<i64>(value) - next_line;
  const Token *file = line->next;
  if (file && file->category == TokenCategory::String && file->encoding() == LiteralEncoding::None)
    _line_map.display_file = _ctx.sources().find_or_add(std::string(file->decoded_str));
  return next;
}

Token *Preprocessor::read_pragma_operator(Token *tok) {
  Token *lparen = tok->next;
  Token *str = lparen->is_punct(Punct::LParen) ? lparen->next : nullptr;
  Token *rparen = (str && str->category == TokenCategory::String) ? str->next : nullptr;
  if (!rparen || !rparen->is_punct(Punct::RParen)) {
    _ctx.report(tok->location, Severity::Error, "_Pragma takes a parenthesized string literal");
    return nullptr;
  }

  // Destringize the operand by dropping its encoding prefix and quotes, then unescaping \" and \\.
  std::string text = "#pragma ";
  std::string_view body = str->text.substr(str->text.find('"') + 1);
  body.remove_suffix(1);
  for (std::size_t i = 0; i < body.size(); ++i) {
    if (body[i] == '\\' && i + 1 < body.size() && (body[i + 1] == '\\' || body[i + 1] == '"')) ++i;
    text.push_back(body[i]);
  }

  Token *site = tok->origin ? tok->origin : tok;
  Token *head = _lexer.tokenize(text, _ctx.short_arena()).head;
  Token *last = head;
  for (Token *t = head; t->category != TokenCategory::Eof; t = t->next) {
    t->location = tok->location;
    t->display_line = site->display_line;
    t->display_file = site->display_file;
    t->origin = site;
    last = t;
  }
  head->set_flag(lex::TokenFlag::AtBol);
  Token *after = rparen->next;
  // The pragma ends its line. A # after it did not start a line, so it must not start a directive.
  if (!after->is_punct(Punct::Hash)) after->set_flag(lex::TokenFlag::AtBol);
  _macros.unlock_until(lparen, after);
  last->next = after;
  return head;
}

TokenList Preprocessor::preprocess_tokens(Token *tok) {
  TokenList out;
  for (; tok && tok->category != TokenCategory::Eof; _macros.unlock_at(tok)) {
    _line_map.apply(tok);
    if (is_ident(tok, "_Pragma")) {
      if (Token *pragma = read_pragma_operator(tok)) {
        tok = pragma;
        continue;
      }
    }
    if (Token *next = expand_macro(tok)) {
      tok = next;
      continue;
    }
    // A # inside an expansion is an ordinary token.
    if (is_hash(tok) && !_macros.has_locks()) {
      tok = run_directive(tok, out);
      continue;
    }
    out.push_back(tok);
    tok = tok->next;
  }
  out.end_with(tok ? tok : new_eof(_ctx.short_arena(), nullptr));
  return out;
}

Token *Preprocessor::expand_tokens(Token *tok) {
  TokenList out;
  for (; tok && tok->category != TokenCategory::Eof; _macros.unlock_at(tok)) {
    if (Token *next = expand_macro(tok)) {
      tok = next;
      continue;
    }
    out.push_back(tok);
    tok = tok->next;
  }
  return out.end_with(tok ? tok : new_eof(_ctx.short_arena(), nullptr));
}

} // namespace pepp::tc::c
