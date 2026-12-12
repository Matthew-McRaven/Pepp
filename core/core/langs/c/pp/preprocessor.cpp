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

namespace pepp::tc::c {
using lex::TokenCategory;

namespace {

// Returns the #pragma line spelled by a string literal, after dropping its encoding prefix and quotes and unescaping
// \" and \\.
std::string destringize(const Token *str) {
  std::string text = "#pragma ";
  std::string_view body = str->text.substr(str->text.find('"') + 1);
  body.remove_suffix(1);
  for (std::size_t i = 0; i < body.size(); ++i) {
    if (body[i] == '\\' && i + 1 < body.size() && (body[i + 1] == '\\' || body[i + 1] == '"')) ++i;
    text.push_back(body[i]);
  }
  return text;
}

} // namespace

Preprocessor::Preprocessor(CompileContext &ctx)
    : _ctx(ctx), _subst(ctx, [this](std::span<Token> tokens) { return expand_tokens(tokens); }) {
  init_predefined_macros();
}

void Preprocessor::clear_sources() {
  for (auto &source : _sources)
    if (const auto *list = std::get_if<ListSource>(&source); list && list->macro) list->macro->locked = false;
  _sources.clear();
  _lock_count = 0;
}

Token *Preprocessor::FileSource::read(bts::ObjectArena &arena) {
  if (Token *tok = std::exchange(pushback, nullptr)) return tok;
  return arena.make<Token>(lexer->next_token());
}

Preprocessor::FileSource &Preprocessor::top_file() { return std::get<FileSource>(_sources.back()); }

void Preprocessor::push_file(support::SourceFileID file, const LineMap &saved_line_map,
                             std::optional<std::size_t> saved_search_index) {
  auto &source = _sources.emplace_back(std::in_place_type<FileSource>);
  auto &pushed = std::get<FileSource>(source);
  pushed.lexer = std::make_unique<Lexer>(_ctx);
  pushed.lexer->open(file);
  pushed.saved_line_map = saved_line_map;
  pushed.saved_search_index = saved_search_index;
}

void Preprocessor::push_list(std::span<Token> list, std::shared_ptr<Macro> macro, bool barrier) {
  if (macro) {
    macro->locked = true;
    ++_lock_count;
  }
  _sources.emplace_back(ListSource{.tokens = list, .macro = std::move(macro), .barrier = barrier});
}

void Preprocessor::push_verbatim(std::span<Token> list) {
  _sources.emplace_back(ListSource{.tokens = list, .verbatim = true});
}

void Preprocessor::pop_source() {
  if (const auto *list = std::get_if<ListSource>(&_sources.back()); list && list->macro) {
    list->macro->locked = false;
    --_lock_count;
  }
  _sources.pop_back();
}

void Preprocessor::pop_file() {
  _line_map = top_file().saved_line_map;
  _includes.search_index = top_file().saved_search_index;
  --_includes.depth;
  _sources.pop_back();
}

void Preprocessor::open(support::SourceFileID file_id) {
  _main_file = file_id;
  _base_file = std::string(_ctx.sources().name(file_id));
  _includes.depth = 0;
  _includes.search_index.reset();
  _line_map = {};
  _conditionals = {};
  clear_sources();
  _reported_unterminated = false;
  push_file(file_id, {}, std::nullopt);
}

Preprocessor::Pulled Preprocessor::pull() {
  for (;;) {
    if (auto *file = std::get_if<FileSource>(&_sources.back())) {
      Token *tok = file->read(_ctx.short_arena());
      _line_map.apply(tok);
      return {tok, true};
    }
    auto &list = std::get<ListSource>(_sources.back());
    if (Token *tok = list.read()) {
      // Tag a token spelling a locked macro, so that it stays unexpanded.
      if (_lock_count != 0 && tok->category == TokenCategory::Ident) {
        const auto macro = _macros.find(tok->text);
        if (macro && macro->locked) tok->set_dont_expand();
      }
      return {tok, false, list.verbatim};
    }
    if (list.barrier) {
      if (!list.eof) list.eof = _ctx.short_arena().make<Token>(eof_token());
      return {list.eof, false};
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
  if (pulled.from_file) top_file().pushback = pulled.tok;
  // A barrier supplies its Eof again by itself.
  else if (!pulled.tok->is_eof()) --std::get<ListSource>(_sources.back()).index;
}

void Preprocessor::refeed(const std::vector<Token> &tokens) {
  if (tokens.empty()) return;
  push_list(_ctx.short_arena().copy_array(std::span<const Token>(tokens)));
}

std::span<Token> Preprocessor::read_line() {
  FileSource &file = top_file();
  std::vector<Token> line;
  for (;;) {
    Token *tok = file.read(_ctx.short_arena());
    // Eof also starts a line.
    if (tok->at_bol()) {
      file.pushback = tok;
      return _ctx.short_arena().copy_array(std::span<const Token>(line));
    }
    line.push_back(*tok);
  }
}

Token *Preprocessor::next() {
  for (;;) {
    const Pulled pulled = pull();
    Token *tok = pulled.tok;
    if (tok->is_eof()) {
      if (_includes.depth > 0 && pulled.from_file) {
        pop_file();
        continue;
      }
      if (_conditionals.depth() != 0 && !_reported_unterminated) {
        report_error(_ctx, {{_main_file, {}}, PPNullaryError::UnterminatedConditional});
        _reported_unterminated = true;
      }
      return tok;
    }
    if (pulled.verbatim) return tok;
    if (pulled.from_file && tok->starts_directive()) {
      run_directive(tok);
      continue;
    }
    if (tok->is_ident("_Pragma") && run_pragma_operator(tok)) continue;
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

Token Preprocessor::next_token() { return *next(); }

bool Preprocessor::eval_const_expr(std::span<Token> tokens) { return evaluate_if(_ctx, read_const_expr(tokens)) != 0; }

Token *Preprocessor::read_defined(Token *defined_tok) {
  Pulled name = pull();
  const bool has_paren = name.tok->is_punct(Punct::LParen);
  if (has_paren) name = pull();
  const bool has_name = name.tok->category == TokenCategory::Ident;
  if (!has_name) {
    report_error(_ctx, {defined_tok->location, PPNullaryError::ExpectedMacroNameAfterDefined});
    unpull(name);
  }
  if (has_paren) {
    if (has_name && peek()->is_punct(Punct::RParen)) pull();
    else report_error(_ctx, {defined_tok->location, PPNullaryError::ExpectedRParenAfterDefined});
  }
  return make_synthetic_int(_ctx.short_arena(), defined_tok, has_name && is_defined(name.tok->text) ? 1 : 0);
}

std::vector<Token> Preprocessor::read_const_expr(std::span<Token> tokens) {
  push_list(tokens, nullptr, true);
  std::vector<Token> out;
  for (;;) {
    Token *t = pull().tok;
    if (t->is_eof()) break;
    if (t->is_ident("defined")) out.push_back(*read_defined(t));
    else if (!try_expand(t)) out.push_back(*t);
  }
  pop_source();
  return out;
}

void Preprocessor::run_line(Token *hash_tok, std::span<Token> operands) {
  // The directive's own tokens keep their physical line.
  const Token &first = operands.empty() ? *hash_tok : operands[0];
  const u32 next_line = first.display_line + 1;
  const std::span<Token> line = expand_tokens(operands);
  if (line.empty() || !line[0].is_category(CCategory::PPNum)) {
    report_error(_ctx, {first.location, PPNullaryError::ExpectedLineNumber});
    return;
  }
  // The line number is a decimal digit sequence, even with a leading 0.
  const std::string_view digits = line[0].text;
  u32 value = 0;
  const auto [end, err] = std::from_chars(digits.data(), digits.data() + digits.size(), value);
  if (err != std::errc{} || end != digits.data() + digits.size() || value > 2147483647) {
    report_error(_ctx, {line[0].location, PPNullaryError::InvalidLineNumber});
    return;
  }
  _line_map.delta = static_cast<i64>(value) - next_line;
  if (const Token &file = token_at(line, 1);
      file.category == TokenCategory::String && file.encoding() == LiteralEncoding::None)
    _line_map.display_file = _ctx.sources().find_or_add(std::string(file.decoded_str));
}

Token *Preprocessor::read_pragma_string(std::vector<Token> &taken) {
  // Takes the next token unless it is Eof, and returns it only if it satisfies the test.
  const auto take = [&](bool (*fits)(const Token &)) -> Token * {
    const Pulled pulled = pull();
    Token *t = pulled.tok;
    if (t->is_eof()) {
      unpull(pulled);
      return nullptr;
    }
    taken.push_back(*t);
    return fits(*t) ? t : nullptr;
  };
  if (!take([](const Token &t) { return t.is_punct(Punct::LParen); })) return nullptr;
  Token *str = take([](const Token &t) { return t.category == TokenCategory::String; });
  if (!str || !take([](const Token &t) { return t.is_punct(Punct::RParen); })) return nullptr;
  return str;
}

bool Preprocessor::run_pragma_operator(Token *tok) {
  std::vector<Token> taken;
  const Token *str = read_pragma_string(taken);
  if (!str) {
    report_error(_ctx, {tok->location, PPNullaryError::PragmaOperand});
    refeed(taken);
    return false;
  }
  const std::string text = destringize(str);

  Token *site = tok->origin ? tok->origin : tok;
  auto lexed = lex_text(_ctx, text, _ctx.short_arena());
  for (Token &t : lexed) {
    t.location = tok->location;
    t.display_line = site->display_line;
    t.display_file = site->display_file;
    t.origin = site;
  }
  const std::span<Token> line = _ctx.short_arena().copy_array(std::span<const Token>(lexed));
  line[0].set_flag(lex::TokenFlag::AtBol);
  // The pragma ends its line. A # after it did not start a line, so it must not start a directive.
  if (Token *after = peek(); !after->is_punct(Punct::Hash)) after->set_flag(lex::TokenFlag::AtBol);
  run_directive_line(&line[0], line.subspan(1));
  return true;
}

} // namespace pepp::tc::c
