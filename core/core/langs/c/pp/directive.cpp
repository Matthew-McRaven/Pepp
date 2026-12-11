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
#include "core/langs/c/pp/error.hpp"
#include "core/langs/c/pp/preprocessor.hpp"
#include "core/macros.hpp"

namespace pepp::tc::c {
namespace {

using lex::TokenCategory;

std::string join_tokens(const Token *tok) {
  std::string out;
  for (const Token *t = tok; t && !t->is_eof(); t = t->next) {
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

// Returns the diagnostic for a conditional stack error.
PPNullaryError conditional_error(ConditionalStack::Error error) {
  switch (error) {
  case ConditionalStack::Error::UnmatchedElseif: return PPNullaryError::StrayElif;
  case ConditionalStack::Error::UnmatchedElse:
  case ConditionalStack::Error::MultipleElse: return PPNullaryError::StrayElse;
  case ConditionalStack::Error::UnmatchedEndif: return PPNullaryError::StrayEndif;
  }
  PEPP_UNREACHABLE();
}

} // namespace

Directive directive_of(const Token &tok) {
  if (tok.is_category(CCategory::PPNum)) return Directive::LineMarker;
  if (tok.category != TokenCategory::Ident) return Directive::Unknown;
  const auto it = std::ranges::find_if(directive_names, [&](const auto &entry) { return entry.first == tok.text; });
  return it == directive_names.end() ? Directive::Unknown : it->second;
}

void Preprocessor::run_directive(Token *hash_tok) {
  run_directive_line(hash_tok, read_line(hash_tok));
  skip_untaken_groups();
}

void Preprocessor::skip_untaken_groups() {
  int nesting = 0;
  while (_conditionals.skipping()) {
    Token *hash_tok = pull_file(_sources.back());
    if (hash_tok->is_eof()) {
      _sources.back().peeked = hash_tok;
      return;
    }
    if (!hash_tok->starts_directive()) continue;
    Token *line = read_line(hash_tok);
    switch (directive_of(*line)) {
    case Directive::If:
    case Directive::Ifdef:
    case Directive::Ifndef: ++nesting; break;
    case Directive::Endif:
      if (nesting == 0) run_directive_line(hash_tok, line);
      else --nesting;
      break;
    case Directive::Else:
    case Directive::Elif:
    case Directive::Elifdef:
    case Directive::Elifndef:
      if (nesting == 0) run_directive_line(hash_tok, line);
      break;
    default: break;
    }
  }
}

void Preprocessor::run_directive_line(Token *hash_tok, Token *tok) {
  // Null directive (# alone on a line).
  if (tok->is_eof()) return;

  switch (const Directive kind = directive_of(*tok)) {
  case Directive::Include:
  case Directive::IncludeNext: return run_include(hash_tok, tok, kind == Directive::IncludeNext);
  case Directive::Define: read_macro_definition(_ctx, _macros, tok->next); return;
  case Directive::Undef: return run_undef(hash_tok, tok);
  case Directive::If: return run_if(tok);
  case Directive::Ifdef:
  case Directive::Ifndef: return run_ifdef(hash_tok, tok, kind == Directive::Ifndef);
  case Directive::Elif:
  case Directive::Elifdef:
  case Directive::Elifndef: return run_elif(hash_tok, tok, kind);
  case Directive::Else: return run_else(hash_tok);
  case Directive::Endif: return run_endif(hash_tok);
  case Directive::Line: return run_line(tok->next);
  case Directive::LineMarker: return run_line(tok);
  case Directive::Error:
  case Directive::Warning:
    return run_diagnostic(hash_tok, tok, kind == Directive::Error ? Severity::Error : Severity::Warning);
  case Directive::Pragma: return run_pragma(hash_tok, tok);
  case Directive::Unknown: break;
  }
  report_error(_ctx, {hash_tok->location, PPUnaryError::InvalidDirective, tok->text});
}

void Preprocessor::run_include(Token *hash_tok, Token *tok, bool is_next) {
  const auto header = read_include_header(tok->next);
  if (!header.path) {
    report_error(_ctx, {hash_tok->location, PPNullaryError::ExpectedIncludeFilename});
    return;
  }
  auto resolved = resolve_header(*header.path, header.is_angled, hash_tok->location.file, is_next);
  if (!resolved) {
    report_error(_ctx, {hash_tok->location, PPUnaryError::HeaderNotFound, *header.path});
    return;
  }
  enter_include(hash_tok, *resolved);
}

void Preprocessor::run_undef(Token *hash_tok, Token *tok) {
  tok = tok->next;
  if (tok->category == TokenCategory::Ident) undef(tok->text);
  else report_error(_ctx, {hash_tok->location, PPNullaryError::ExpectedMacroNameAfterUndef});
}

void Preprocessor::run_if(Token *tok) {
  _conditionals.on_if(eval_const_expr(copy_line(_ctx.short_arena(), tok->next).tokens));
}

void Preprocessor::run_ifdef(Token *hash_tok, Token *tok, bool negated) {
  tok = tok->next;
  bool val = false;
  if (tok->category == TokenCategory::Ident) val = is_defined(tok->text);
  else report_error(_ctx, {hash_tok->location, PPNullaryError::ExpectedMacroNameAfterIfdef});
  _conditionals.on_if(negated ? !val : val);
}

void Preprocessor::run_elif(Token *hash_tok, Token *tok, Directive kind) {
  const bool has_expression = kind == Directive::Elif;
  const bool negated = kind == Directive::Elifndef;
  Token *operand = tok->next;
  // Read the group's condition only if no earlier group was taken.
  const auto holds = [&]() -> bool {
    if (has_expression) return eval_const_expr(copy_line(_ctx.short_arena(), operand).tokens);
    bool val = false;
    if (operand->category == TokenCategory::Ident) val = is_defined(operand->text);
    else report_error(_ctx, {hash_tok->location, PPNullaryError::ExpectedMacroNameAfterElifdef});
    return negated ? !val : val;
  };
  if (const auto ok = _conditionals.on_elseif(holds); !ok)
    report_error(_ctx, {hash_tok->location, conditional_error(ok.error())});
}

void Preprocessor::run_else(Token *hash_tok) {
  if (const auto ok = _conditionals.on_else(); !ok)
    report_error(_ctx, {hash_tok->location, conditional_error(ok.error())});
}

void Preprocessor::run_endif(Token *hash_tok) {
  if (const auto ok = _conditionals.on_endif(); !ok)
    report_error(_ctx, {hash_tok->location, conditional_error(ok.error())});
}

void Preprocessor::run_diagnostic(Token *hash_tok, Token *tok, Severity severity) {
  _ctx.report(hash_tok->location, severity, join_tokens(tok->next));
}

void Preprocessor::run_pragma(Token *hash_tok, Token *tok) {
  if (tok->next && tok->next->is_ident("once")) {
    if (hash_tok->location.file)
      _includes.pragma_once.insert(VirtualFS::normalize_path(_ctx.sources().name(hash_tok->location.file)));
    return;
  }
  // Keep any other pragma for later stages and -E output.
  _ready.push_back(hash_tok);
  for (Token *t = tok; !t->is_eof(); t = t->next) {
    _line_map.apply(t);
    _ready.push_back(t);
  }
}

} // namespace pepp::tc::c
