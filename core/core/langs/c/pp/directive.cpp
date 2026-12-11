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

#include "core/langs/c/pp/directive.hpp"
#include <algorithm>
#include <array>
#include <string>
#include <string_view>
#include <utility>
#include "core/langs/c/pp/predicates.hpp"
#include "core/langs/c/pp/preprocessor.hpp"
#include "fmt/format.h"

namespace pepp::tc::c {
namespace {

using lex::TokenCategory;

std::string join_tokens(const Token *tok) {
  std::string out;
  for (const Token *t = tok; t && t->category != TokenCategory::Eof; t = t->next) {
    if (!out.empty() && t->has_space()) out.push_back(' ');
    out.append(t->text);
  }
  return out;
}

constexpr std::array<std::pair<std::string_view, Directive>, 16> directive_names = {{
    {"include", Directive::Include},
    {"include_next", Directive::IncludeNext},
    {"define", Directive::Define},
    {"undef", Directive::Undef},
    {"if", Directive::If},
    {"ifdef", Directive::Ifdef},
    {"ifndef", Directive::Ifndef},
    {"elif", Directive::Elif},
    {"elifdef", Directive::Elifdef},
    {"elifndef", Directive::Elifndef},
    {"else", Directive::Else},
    {"endif", Directive::Endif},
    {"line", Directive::Line},
    {"error", Directive::Error},
    {"warning", Directive::Warning},
    {"pragma", Directive::Pragma},
}};

} // namespace

Directive directive_of(const Token *tok) {
  if (!tok) return Directive::Unknown;
  if (tok->is_category(CCategory::PPNum)) return Directive::LineMarker;
  if (tok->category != TokenCategory::Ident) return Directive::Unknown;
  const auto it = std::ranges::find_if(directive_names, [&](const auto &entry) { return entry.first == tok->text; });
  return it == directive_names.end() ? Directive::Unknown : it->second;
}

Token *Preprocessor::skip_cond_incl(Token *tok) {
  int nesting = 0;
  while (tok && tok->category != TokenCategory::Eof) {
    if (is_hash(tok)) {
      switch (directive_of(tok->next)) {
      case Directive::If:
      case Directive::Ifdef:
      case Directive::Ifndef: ++nesting; break;
      case Directive::Endif:
        if (nesting == 0) return tok;
        --nesting;
        break;
      case Directive::Else:
      case Directive::Elif:
      case Directive::Elifdef:
      case Directive::Elifndef:
        if (nesting == 0) return tok;
        break;
      default: break;
      }
    }
    tok = tok->next;
  }
  return tok;
}

Token *Preprocessor::run_directive(Token *hash_tok, TokenList &out) {
  Token *tok = hash_tok->next;

  // Null directive (# alone on a line).
  if (!tok || tok->at_bol() || tok->category == TokenCategory::Eof) return tok;

  switch (const Directive kind = directive_of(tok)) {
  case Directive::Include:
  case Directive::IncludeNext: return run_include(hash_tok, tok, kind == Directive::IncludeNext, out);
  case Directive::Define: return read_macro_definition(_ctx, _macros, tok->next);
  case Directive::Undef: return run_undef(hash_tok, tok);
  case Directive::If: return run_if(tok);
  case Directive::Ifdef:
  case Directive::Ifndef: return run_ifdef(hash_tok, tok, kind == Directive::Ifndef);
  case Directive::Elif:
  case Directive::Elifdef:
  case Directive::Elifndef: return run_elif(hash_tok, tok, kind);
  case Directive::Else: return run_else(hash_tok, tok);
  case Directive::Endif: return run_endif(hash_tok, tok);
  case Directive::Line: return run_line(tok->next);
  case Directive::LineMarker: return run_line(tok);
  case Directive::Error:
  case Directive::Warning:
    return run_diagnostic(hash_tok, tok, kind == Directive::Error ? Severity::Error : Severity::Warning);
  case Directive::Pragma: return run_pragma(hash_tok, tok, out);
  case Directive::Unknown: break;
  }
  _ctx.report(hash_tok->location, Severity::Error, fmt::format("invalid preprocessing directive '#{}'", tok->text));
  return skip_line(tok->next);
}

Token *Preprocessor::run_include(Token *hash_tok, Token *tok, bool is_next, TokenList &out) {
  const auto header = read_include_header(tok->next);
  tok = skip_line(header.next);
  if (!header.path) {
    _ctx.report(hash_tok->location, Severity::Error, "expected filename in #include");
    return tok;
  }
  auto resolved = resolve_header(*header.path, header.is_angled, hash_tok->location.file, is_next);
  if (!resolved) {
    _ctx.report(hash_tok->location, Severity::Error, fmt::format("header '{}' not found", *header.path));
    return tok;
  }
  Token *included = include_file(hash_tok, *resolved);
  for (Token *t = included; t && t->category != TokenCategory::Eof; t = t->next) out.push_back(t);
  return tok;
}

Token *Preprocessor::run_undef(Token *hash_tok, Token *tok) {
  tok = tok->next;
  if (tok && tok->category == TokenCategory::Ident && !tok->at_bol()) {
    undef(tok->text);
    return skip_line(tok->next);
  }
  _ctx.report(hash_tok->location, Severity::Error, "expected macro name in #undef");
  return skip_line(tok);
}

Token *Preprocessor::run_if(Token *tok) {
  const auto [line, next] = copy_line(_ctx.short_arena(), tok->next);
  _conditionals.on_if(eval_const_expr(line));
  return _conditionals.skipping() ? skip_cond_incl(next) : next;
}

Token *Preprocessor::run_ifdef(Token *hash_tok, Token *tok, bool negated) {
  tok = tok->next;
  bool val = false;
  if (tok && tok->category == TokenCategory::Ident && !tok->at_bol()) {
    val = is_defined(tok->text);
    tok = skip_line(tok->next);
  } else {
    _ctx.report(hash_tok->location, Severity::Error, "expected macro name in #ifdef/#ifndef");
    tok = skip_line(tok);
  }
  _conditionals.on_if(negated ? !val : val);
  return _conditionals.skipping() ? skip_cond_incl(tok) : tok;
}

Token *Preprocessor::run_elif(Token *hash_tok, Token *tok, Directive kind) {
  const bool has_expression = kind == Directive::Elif;
  const bool negated = kind == Directive::Elifndef;
  // Read the group's condition only if no earlier group was taken. Otherwise, skip the whole line.
  bool read_condition = false;
  Token *next = tok->next;
  const auto holds = [&]() -> bool {
    read_condition = true;
    if (has_expression) {
      const auto [line, after] = copy_line(_ctx.short_arena(), next);
      next = after;
      return eval_const_expr(line);
    }
    bool val = false;
    if (next && next->category == TokenCategory::Ident && !next->at_bol()) {
      val = is_defined(next->text);
      next = skip_line(next->next);
    } else {
      _ctx.report(hash_tok->location, Severity::Error, "expected macro name in #elifdef/#elifndef");
      next = skip_line(next);
    }
    return negated ? !val : val;
  };
  if (!_conditionals.on_elseif(holds)) {
    _ctx.report(hash_tok->location, Severity::Error, "stray #elif directive");
    return skip_line(tok->next);
  }
  if (!read_condition) next = skip_line(next);
  return _conditionals.skipping() ? skip_cond_incl(next) : next;
}

Token *Preprocessor::run_else(Token *hash_tok, Token *tok) {
  if (!_conditionals.on_else()) {
    _ctx.report(hash_tok->location, Severity::Error, "stray #else directive");
    return skip_line(tok->next);
  }
  tok = skip_line(tok->next);
  return _conditionals.skipping() ? skip_cond_incl(tok) : tok;
}

Token *Preprocessor::run_endif(Token *hash_tok, Token *tok) {
  if (!_conditionals.on_endif()) _ctx.report(hash_tok->location, Severity::Error, "stray #endif directive");
  return skip_line(tok->next);
}

Token *Preprocessor::run_diagnostic(Token *hash_tok, Token *tok, Severity severity) {
  const auto [message, next] = copy_line(_ctx.short_arena(), tok->next);
  _ctx.report(hash_tok->location, severity, join_tokens(message));
  return next;
}

Token *Preprocessor::run_pragma(Token *hash_tok, Token *tok, TokenList &out) {
  if (is_ident(tok->next, "once")) {
    if (hash_tok->location.file)
      _includes.pragma_once.insert(VirtualFS::normalize_path(_ctx.sources().name(hash_tok->location.file)));
    return skip_line(tok->next);
  }
  // Keep any other pragma for later stages and -E output.
  Token *end = skip_line(tok);
  out.push_back(hash_tok);
  for (Token *t = tok; t != end; t = t->next) {
    _line_map.apply(t);
    out.push_back(t);
  }
  return end;
}

} // namespace pepp::tc::c
