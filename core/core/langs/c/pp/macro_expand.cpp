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

Token *Preprocessor::expand_tokens(Token *list) {
  push_list(list, nullptr, true);
  TokenList out;
  for (;;) {
    Token *tok = pull();
    if (tok->category == TokenCategory::Eof) break;
    if (try_expand(tok)) continue;
    out.push_back(tok);
  }
  pop_source();
  return out.end_with(new_eof(_ctx.short_arena(), list));
}

bool Preprocessor::try_expand(Token *tok) {
  if (tok->category != TokenCategory::Ident || tok->dont_expand()) return false;
  const std::shared_ptr<Macro> macro = _macros.find(tok->text);
  if (!macro) return false;
  if (macro->locked) {
    tok->set_dont_expand();
    return false;
  }

  if (macro->builtin != Builtin::None) {
    push_list(expand_builtin(macro->builtin, tok));
    return true;
  }

  std::vector<MacroArg> args;
  if (!macro->is_objlike) {
    if (!peek()->is_punct(Punct::LParen)) return false;
    Token *lparen = pull();
    Token *collected = collect_args(tok, lparen);
    if (!collected) return false;
    args = read_args(*macro, tok, collected);
  }
  push_expansion(macro, _subst.run(*macro, macro->body, args, tok), tok);
  return true;
}

// Puts back the parenthesis and the tokens read after it.
void Preprocessor::refeed_unterminated(Token *lparen, TokenList &run) {
  TokenList plain;
  plain.push_back(lparen);
  if (run.head) {
    plain.tail->next = run.head;
    plain.tail = run.tail;
  }
  refeed(plain);
}

// Reads the arguments of an invocation as one run of tokens, executing directives between them while the file
// supplies the tokens. Returns the run without the closing parenthesis, or nullptr if the invocation is unterminated.
Token *Preprocessor::collect_args(Token *call, Token *lparen) {
  TokenList run;
  int depth = 0;
  // Pop an included file that ends inside the arguments. The file holding the call ends the invocation instead.
  const u32 call_depth = _includes.depth;
  for (;;) {
    Token *tok = pull();
    if (tok->category == TokenCategory::Eof) {
      if (_from_file && _includes.depth > call_depth) {
        pop_file();
        continue;
      }
      _ctx.report(call->location, Severity::Error, fmt::format("unterminated invocation of macro '{}'", call->text));
      unpull(tok);
      refeed_unterminated(lparen, run);
      return nullptr;
    }
    if (_from_file && is_hash(tok)) {
      run_directive(tok);
      continue;
    }
    if (depth == 0 && tok->is_punct(Punct::RParen)) return run.end_with(new_eof(_ctx.short_arena(), call));
    if (tok->at_bol()) {
      tok->set_flag(lex::TokenFlag::AtBol, false);
      tok->set_flag(lex::TokenFlag::HasSpace);
    }
    run.push_back(tok);
    if (tok->is_punct(Punct::LParen)) ++depth;
    else if (tok->is_punct(Punct::RParen)) --depth;
  }
}

// Splits the run collected by collect_args at its top-level commas.
std::vector<MacroArg> Preprocessor::read_args(const Macro &macro, Token *call, Token *tokens) {
  std::vector<MacroArg> args;
  Token *cur = tokens;

  auto read_one_arg = [&](bool read_rest) -> Token * {
    TokenList arg;
    int depth = 0;
    while (cur->category != TokenCategory::Eof) {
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
    if (cur->category != TokenCategory::Eof) {
      if (!macro.params.empty() && cur->is_punct(Punct::Comma)) cur = cur->next;
      va_toks = read_one_arg(true);
    }
    args.push_back({macro.va_args_name, va_toks, nullptr, true});
  }

  if (cur->category != TokenCategory::Eof)
    _ctx.report(call->location, Severity::Error, fmt::format("too many arguments to macro '{}'", call->text));
  return args;
}

// Pushes an expansion ahead of the token after the call. An empty expansion copies the call's spacing onto that token.
void Preprocessor::push_expansion(const std::shared_ptr<Macro> &macro, Token *body, Token *call) {
  if (!body || body->category == TokenCategory::Eof) {
    Token *stop = peek();
    if (call->has_space()) stop->set_flag(lex::TokenFlag::HasSpace);
    // A # after an empty expansion did not start its line, so it must not start a directive.
    if (call->at_bol() && !stop->is_punct(Punct::Hash)) stop->set_flag(lex::TokenFlag::AtBol);
    return;
  }
  Token *site = call->origin ? call->origin : call;
  for (Token *t = body; t && t->category != TokenCategory::Eof; t = t->next) {
    t->origin = site;
    t->display_line = site->display_line;
    t->display_file = site->display_file;
  }
  body->set_flag(lex::TokenFlag::AtBol, call->at_bol());
  body->set_flag(lex::TokenFlag::HasSpace, call->has_space());
  push_list(body, macro);
}

} // namespace pepp::tc::c
