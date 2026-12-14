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

#include "core/langs/c/pp/preproc.hpp"
#include <utility>
#include "core/langs/c/lex/lexer.hpp"
#include "core/langs/c/pp/if_expr.hpp"

namespace pepp::tc::c {
using lex::TokenCategory;

namespace {

// Returns the #pragma line written in a string literal, after dropping its encoding prefix and quotes and unescaping
// \" and \\.
std::string destringize(const Token &str) {
  std::string text = "#pragma ";
  std::string_view body = str.text.substr(str.text.find('"') + 1);
  body.remove_suffix(1);
  for (std::size_t i = 0; i < body.size(); ++i) {
    if (body[i] == '\\' && i + 1 < body.size() && (body[i + 1] == '\\' || body[i + 1] == '"')) ++i;
    text.push_back(body[i]);
  }
  return text;
}

} // namespace

Preprocessor::Preprocessor(CompileContext &ctx)
    : _ctx(ctx),
      _macros(ctx.long_arena(), ctx.idents()),
      _sources(ctx, _macros),
      _subst(ctx, [this](std::span<Token> tokens) { return expand_tokens(tokens); }) {
  install_predefined_macros(ctx, _macros);
}

void Preprocessor::define_cli(std::string_view spec) {
  const auto eq = spec.find('=');
  if (eq == std::string_view::npos) define(spec, "1");
  else define(spec.substr(0, eq), spec.substr(eq + 1));
}

void Preprocessor::define(std::string_view name, std::string_view body) {
  define_object_like_macro(_ctx, _macros, name, body);
}

void Preprocessor::undef(std::string_view name) { _macros.remove(name); }

bool Preprocessor::is_defined(std::string_view name) const { return _macros.contains(name); }

void Preprocessor::open(support::SourceFileID file_id) {
  _sources.open(file_id);
  _conditionals = {};
  _reported_unterminated = false;
}

Token *Preprocessor::next_token() {
  for (;;) {
    const auto pulled = _sources.pull();
    Token *tok = pulled.tok;
    if (tok->is_eof()) {
      if (_sources.include_depth() > 0 && pulled.origin == SourceStack::TokenOrigin::File) {
        _sources.leave_include();
        continue;
      }
      if (_conditionals.depth() != 0 && !_reported_unterminated) {
        const support::SourceLocation location{_sources.main_file(), {}};
        report_error(_ctx, {location, PPNullaryError::UnterminatedConditional});
        _reported_unterminated = true;
      }
      return tok;
    }
    if (pulled.origin == SourceStack::TokenOrigin::Verbatim) return tok;
    if (pulled.origin == SourceStack::TokenOrigin::File && tok->starts_directive()) {
      if (const auto pragma = run_directive(tok)) _sources.push_verbatim(*pragma);
      continue;
    }
    if (tok->is_ident(ReservedIdent::PragmaOperator) && run_pragma_operator(tok)) continue;
    if (try_expand(tok)) continue;
    return tok;
  }
}

std::expected<void, PPError> Preprocessor::open_file(std::string_view path) {
  const auto id = load_file(VirtualFS::normalize_path(path));
  if (!id) return std::unexpected(PPError({}, PPUnaryError::CannotOpenSource, path));
  open(id);
  return {};
}

std::expected<void, PPError> Preprocessor::open_string(std::string name, std::string contents) {
  const auto id = _ctx.sources().find_or_add(std::move(name));
  if (!_ctx.sources().set_contents(id, contents))
    return std::unexpected(PPError({}, PPUnaryError::SourceAlreadyRead, _ctx.sources().name(id)));
  open(id);
  return {};
}

bool Preprocessor::eval_const_expr(const SpanCursor &cursor) {
  const auto &last = cursor.line().back().location;
  const support::SourceLocation line_end{last.file, support::LocationInterval(last.span.upper())};
  const auto tokens = read_const_expr(cursor.rest());
  return evaluate_if(_ctx, tokens, line_end) != 0;
}

Token *Preprocessor::read_defined(Token *defined_tok) {
  auto name = _sources.pull();
  const bool has_paren = name.tok->is_punct(Punct::LParen);
  if (has_paren) name = _sources.pull();
  const bool has_name = name.tok->category == TokenCategory::Ident;
  if (!has_name) {
    report_error(_ctx, {*defined_tok, PPNullaryError::ExpectedMacroNameAfterDefined});
    _sources.unpull(name);
  }
  if (has_paren) {
    if (has_name && _sources.peek()->is_punct(Punct::RParen)) _sources.pull();
    else report_error(_ctx, {*defined_tok, PPNullaryError::ExpectedRParenAfterDefined});
  }
  return make_synthetic_int(_ctx.short_arena(), *defined_tok, has_name && _macros.contains(*name.tok) ? 1 : 0);
}

Preprocessor::PragmaOperand Preprocessor::read_pragma_operand() {
  constexpr bool (*predicates[])(const Token &) = {
      [](const Token &tok) { return tok.is_punct(Punct::LParen); },
      [](const Token &tok) { return tok.category == TokenCategory::String; },
      [](const Token &tok) { return tok.is_punct(Punct::RParen); },
  };
  PragmaOperand operand;
  for (const auto matches : predicates) {
    const auto pulled = _sources.pull();
    const Token &tok = *pulled.tok;
    if (tok.is_eof()) {
      _sources.unpull(pulled);
      return operand;
    }
    operand.tokens.push_back(tok);
    if (!matches(tok)) return operand;
  }
  operand.complete = true;
  return operand;
}

bool Preprocessor::run_pragma_operator(Token *tok) {
  const auto operand = read_pragma_operand();
  if (!operand.complete) {
    report_error(_ctx, {*tok, PPNullaryError::PragmaOperand});
    _sources.replay(operand.tokens);
    return false;
  }
  const std::string text = destringize(operand.tokens[1]);

  auto lexed = lex_text(_ctx, text, _ctx.short_arena());
  for (Token &t : lexed) {
    t.location = tok->location;
    t.expansion = tok->expansion;
  }
  const std::span<Token> line = _ctx.short_arena().copy_array(std::span<const Token>(lexed));
  line[0].set_flag(lex::TokenFlag::AtBol);
  // The pragma ends its line. A # after it did not start a line, so it must not start a directive.
  if (Token *after = _sources.peek(); !after->is_punct(Punct::Hash)) after->set_flag(lex::TokenFlag::AtBol);
  if (const auto pragma = run_directive_line(&line[0], line.subspan(1))) _sources.push_verbatim(*pragma);
  return true;
}

} // namespace pepp::tc::c
