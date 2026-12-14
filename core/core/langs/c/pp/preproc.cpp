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
      _subst(ctx, [this](std::span<Token> tokens) { return expand_tokens(tokens); }) {
  init_predefined_macros();
}

Token *Preprocessor::FileSource::read() {
  if (Token *tok = std::exchange(pushback, nullptr)) return tok;
  return lexer->next_token();
}

Preprocessor::FileSource &Preprocessor::top_file() { return std::get<FileSource>(_sources.back()); }

void Preprocessor::push_file(support::SourceFileID file, std::optional<std::size_t> saved_search_index) {
  auto lexer = std::make_unique<Lexer>(_ctx);
  lexer->open(file);
  _sources.emplace_back(FileSource{.lexer = std::move(lexer), .saved_search_index = saved_search_index});
}

void Preprocessor::push_ordinary(std::span<Token> list, Macro *macro) {
  _sources.emplace_back(ListSource{.mode = ListSource::Mode::Ordinary, .tokens = list, .macro = macro});
  if (macro) {
    macro->locked = true;
    ++_lock_count;
  }
}

void Preprocessor::push_bounded(std::span<Token> list) {
  _sources.emplace_back(ListSource{.mode = ListSource::Mode::Bounded, .tokens = list});
}

void Preprocessor::push_verbatim(std::span<Token> list) {
  _sources.emplace_back(ListSource{.mode = ListSource::Mode::Verbatim, .tokens = list});
}

void Preprocessor::pop_source() {
  const auto &source = _sources.back();
  if (const auto *list = std::get_if<ListSource>(&source)) {
    if (list->macro) {
      list->macro->locked = false;
      --_lock_count;
    }
  } else if (_includes.depth > 0) {
    _includes.search_index = std::get<FileSource>(source).saved_search_index;
    --_includes.depth;
  }
  _sources.pop_back();
}

void Preprocessor::open(support::SourceFileID file_id) {
  while (!_sources.empty()) pop_source();
  _main_file = file_id;
  _base_file = std::string(_ctx.sources().name(file_id));
  _includes.search_index.reset();
  _conditionals = {};
  _reported_unterminated = false;
  push_file(file_id, std::nullopt);
}

Preprocessor::Pulled Preprocessor::pull() {
  for (;;) {
    if (auto *file = std::get_if<FileSource>(&_sources.back())) return {file->read(), TokenOrigin::File};
    auto &list = std::get<ListSource>(_sources.back());
    if (Token *tok = list.read()) {
      // Tag an identifier of a locked macro, so that it stays unexpanded.
      if (_lock_count != 0 && tok->category == TokenCategory::Ident) {
        const Macro *macro = _macros.find(*tok);
        if (macro && macro->locked) tok->set_dont_expand();
      }
      return {tok, list.mode == ListSource::Mode::Verbatim ? TokenOrigin::Verbatim : TokenOrigin::List};
    }
    if (list.mode == ListSource::Mode::Bounded) {
      if (!list.eof) list.eof = _ctx.short_arena().make<Token>(eof_token());
      return {list.eof, TokenOrigin::BoundedEof};
    }
    pop_source();
  }
}

Token *Preprocessor::peek() {
  const Pulled pulled = pull();
  unpull(pulled);
  return pulled.tok;
}

void Preprocessor::unpull(const Pulled &pulled) {
  if (pulled.origin == TokenOrigin::File) top_file().pushback = pulled.tok;
  else if (pulled.origin != TokenOrigin::BoundedEof) --std::get<ListSource>(_sources.back()).index;
}

void Preprocessor::refeed(const std::vector<Token> &tokens) {
  if (tokens.empty()) return;
  push_ordinary(_ctx.short_arena().copy_array(std::span<const Token>(tokens)));
}

std::span<Token> Preprocessor::read_line() {
  FileSource &file = top_file();
  std::vector<Token> line;
  for (;;) {
    Token *tok = file.read();
    // Eof also starts a line.
    if (tok->at_bol()) {
      file.pushback = tok;
      return _ctx.short_arena().copy_array(std::span<const Token>(line));
    }
    line.push_back(*tok);
  }
}

Token *Preprocessor::next_token() {
  for (;;) {
    const Pulled pulled = pull();
    Token *tok = pulled.tok;
    if (tok->is_eof()) {
      if (_includes.depth > 0 && pulled.origin == TokenOrigin::File) {
        pop_source();
        continue;
      }
      if (_conditionals.depth() != 0 && !_reported_unterminated) {
        report_error(_ctx, {support::SourceLocation{_main_file, {}}, PPNullaryError::UnterminatedConditional});
        _reported_unterminated = true;
      }
      return tok;
    }
    if (pulled.origin == TokenOrigin::Verbatim) return tok;
    if (pulled.origin == TokenOrigin::File && tok->starts_directive()) {
      if (const auto pragma = run_directive(tok)) push_verbatim(*pragma);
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
  Pulled name = pull();
  const bool has_paren = name.tok->is_punct(Punct::LParen);
  if (has_paren) name = pull();
  const bool has_name = name.tok->category == TokenCategory::Ident;
  if (!has_name) {
    report_error(_ctx, {*defined_tok, PPNullaryError::ExpectedMacroNameAfterDefined});
    unpull(name);
  }
  if (has_paren) {
    if (has_name && peek()->is_punct(Punct::RParen)) pull();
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
    const Pulled pulled = pull();
    const Token &tok = *pulled.tok;
    if (tok.is_eof()) {
      unpull(pulled);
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
    refeed(operand.tokens);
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
  if (Token *after = peek(); !after->is_punct(Punct::Hash)) after->set_flag(lex::TokenFlag::AtBol);
  if (const auto pragma = run_directive_line(&line[0], line.subspan(1))) push_verbatim(*pragma);
  return true;
}

} // namespace pepp::tc::c
