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
#include "core/langs/c/pp/predicates.hpp"
#include "fmt/format.h"

namespace pepp::tc::c {
namespace {

using lex::TokenCategory;

} // namespace

Token *Preprocessor::expand_macro(Token *tok) {
  if (!tok || tok->category != TokenCategory::Ident || tok->dont_expand()) return nullptr;
  const std::shared_ptr<Macro> macro = _macros.find(tok->text);
  if (!macro) return nullptr;
  if (macro->locked) {
    tok->set_dont_expand();
    return nullptr;
  }

  if (macro->builtin != Builtin::None) {
    const auto [replacement, next] = expand_builtin(macro->builtin, tok);
    _macros.unlock_until(tok->next, next);
    replacement->next = next;
    return replacement;
  }

  std::vector<MacroArg> args;
  Token *stop = tok->next;
  if (!macro->is_objlike) {
    if (!tok->next || !tok->next->is_punct(Punct::LParen)) return nullptr;
    stop = prepare_args(tok->next);
    if (!stop) {
      _ctx.report(tok->location, Severity::Error, fmt::format("unterminated invocation of macro '{}'", tok->text));
      return nullptr;
    }
    args = read_args(*macro, tok, stop);
  }

  Token *next = insert_expansion(_subst.run(*macro, macro->body, args, tok), stop, tok);
  if (next != stop) _macros.lock(macro, stop);
  return next;
}

// Joins the arguments of an invocation into one run of tokens, executing directives between them while no macro is
// locked. Returns the token after the closing parenthesis, or nullptr if the invocation is unterminated.
Token *Preprocessor::prepare_args(Token *lparen) {
  _macros.unlock_at(lparen);
  TokenList run{lparen, lparen};
  int depth = 0;
  for (Token *tok = lparen->next;;) {
    if (!tok || tok->category == TokenCategory::Eof) {
      // Unlink the directives already executed, so that the scan does not run them again.
      run.end_with(tok);
      return nullptr;
    }
    if (!_macros.has_locks()) {
      if (is_hash(tok)) {
        tok = run_directive(tok, run);
        continue;
      }
    } else {
      // Unlock macros whose expansion ends at this token.
      _macros.unlock_at(tok);
      if (tok->category == TokenCategory::Ident) {
        const auto locked = _macros.find(tok->text);
        if (locked && locked->locked) tok->set_dont_expand();
      }
    }

    run.push_back(tok);
    if (tok->at_bol()) {
      tok->set_flag(lex::TokenFlag::AtBol, false);
      tok->set_flag(lex::TokenFlag::HasSpace);
    }
    if (depth == 0 && tok->is_punct(Punct::RParen)) return tok->next;
    if (tok->is_punct(Punct::LParen)) ++depth;
    else if (tok->is_punct(Punct::RParen)) --depth;
    tok = tok->next;
  }
}

// Splits the run joined by prepare_args at its top-level commas. stop is the token after the closing parenthesis.
std::vector<MacroArg> Preprocessor::read_args(const Macro &macro, Token *call, const Token *stop) {
  std::vector<MacroArg> args;
  Token *cur = call->next->next;

  auto read_one_arg = [&](bool read_rest) -> Token * {
    TokenList arg;
    int depth = 0;
    while (cur->next != stop || !cur->is_punct(Punct::RParen)) {
      if (depth == 0 && !read_rest && cur->is_punct(Punct::Comma)) break;
      if (cur->is_punct(Punct::LParen)) ++depth;
      else if (cur->is_punct(Punct::RParen)) --depth;
      arg.push_back(clone_token(_ctx.short_arena(), cur));
      cur = cur->next;
    }
    return arg.end_with(new_eof(_ctx.short_arena(), call));
  };

  for (std::size_t i = 0; i < macro.params.size(); ++i) {
    if (i > 0) {
      if (cur->is_punct(Punct::Comma)) cur = cur->next;
      else _ctx.report(call->location, Severity::Error, fmt::format("too few arguments to macro '{}'", call->text));
    }
    args.push_back({macro.params[i], read_one_arg(false)});
  }

  if (macro.is_variadic()) {
    Token *va_toks = new_eof(_ctx.short_arena(), call);
    if (cur->next != stop) {
      if (!macro.params.empty() && cur->is_punct(Punct::Comma)) cur = cur->next;
      va_toks = read_one_arg(true);
    }
    args.push_back({macro.va_args_name, va_toks, nullptr, true});
  }

  if (cur->next != stop)
    _ctx.report(call->location, Severity::Error, fmt::format("too many arguments to macro '{}'", call->text));
  return args;
}

// Links an expansion before the token following the call. Returns the expansion's first token, or the following token
// if the expansion is empty.
Token *Preprocessor::insert_expansion(Token *body, Token *stop, Token *call) {
  if (!body || body->category == TokenCategory::Eof) {
    if (call->has_space()) stop->set_flag(lex::TokenFlag::HasSpace);
    // A # after an empty expansion did not start its line, so it must not start a directive.
    if (call->at_bol() && !stop->is_punct(Punct::Hash)) stop->set_flag(lex::TokenFlag::AtBol);
    return stop;
  }
  Token *site = call->origin ? call->origin : call;
  Token *last = body;
  for (Token *t = body; t && t->category != TokenCategory::Eof; t = t->next) {
    t->origin = site;
    t->display_line = site->display_line;
    t->display_file = site->display_file;
    last = t;
  }
  body->set_flag(lex::TokenFlag::AtBol, call->at_bol());
  body->set_flag(lex::TokenFlag::HasSpace, call->has_space());
  last->next = stop;
  return body;
}

} // namespace pepp::tc::c
