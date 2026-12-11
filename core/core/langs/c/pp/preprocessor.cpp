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
    : _ctx(ctx), _lexer(ctx), _subst(ctx, _lexer, [this](Token *tok) { return expand_tokens(tok); }) {
  init_predefined_macros();
}

void Preprocessor::clear_sources() {
  for (auto &source : _sources)
    if (source.macro) source.macro->locked = false;
  _sources.clear();
  _lock_count = 0;
}

void Preprocessor::push_file(support::SourceFileID file, const LineMap &saved_line_map,
                             std::optional<std::size_t> saved_search_index) {
  settle_peeked();
  auto &source = _sources.emplace_back();
  source.lexer = std::make_unique<Lexer>(_ctx);
  source.lexer->open(file);
  source.saved_line_map = saved_line_map;
  source.saved_search_index = saved_search_index;
}

void Preprocessor::push_list(Token *list, std::shared_ptr<Macro> macro, bool barrier) {
  settle_peeked();
  if (macro) {
    macro->locked = true;
    ++_lock_count;
  }
  auto &source = _sources.emplace_back();
  source.cur = list;
  source.macro = std::move(macro);
  source.barrier = barrier;
}

void Preprocessor::pop_source() {
  if (const auto &macro = _sources.back().macro) {
    macro->locked = false;
    --_lock_count;
  }
  _sources.pop_back();
}

void Preprocessor::pop_file() {
  _line_map = _sources.back().saved_line_map;
  _includes.search_index = _sources.back().saved_search_index;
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
  _ready.clear();
  _peeked = nullptr;
  _reported_unterminated = false;
  push_file(file_id, {}, std::nullopt);
}

Token *Preprocessor::pull_file(Source &file) {
  if (Token *tok = std::exchange(file.peeked, nullptr)) return tok;
  Token *tok = _ctx.short_arena().make<Token>();
  file.lexer->lex_into(*tok);
  return tok;
}

Token *Preprocessor::pull() {
  if (_peeked) {
    _from_file = _peeked_from_file;
    return std::exchange(_peeked, nullptr);
  }
  for (;;) {
    Source &top = _sources.back();
    if (top.lexer) {
      _from_file = true;
      Token *tok = pull_file(top);
      _line_map.apply(tok);
      return tok;
    }
    _from_file = false;
    if (top.cur && top.cur->category != TokenCategory::Eof) {
      Token *tok = top.cur;
      top.cur = tok->next;
      // Tag a token spelling a locked macro, so that it stays unexpanded.
      if (_lock_count != 0 && tok->category == TokenCategory::Ident) {
        const auto macro = _macros.find(tok->text);
        if (macro && macro->locked) tok->set_dont_expand();
      }
      return tok;
    }
    if (top.barrier) {
      if (!top.cur) top.cur = new_eof(_ctx.short_arena(), nullptr);
      return top.cur;
    }
    pop_source();
  }
}

Token *Preprocessor::peek() {
  if (!_peeked) {
    _peeked = pull();
    _peeked_from_file = _from_file;
  }
  return _peeked;
}

void Preprocessor::unpull(Token *tok) {
  Source &top = _sources.back();
  if (_from_file) top.peeked = tok;
  // A barrier supplies its Eof again by itself.
  else if (tok->category != TokenCategory::Eof) top.cur = tok;
}

void Preprocessor::settle_peeked() {
  if (!_peeked) return;
  _from_file = _peeked_from_file;
  unpull(std::exchange(_peeked, nullptr));
}

void Preprocessor::refeed(TokenList &tokens) {
  if (!tokens.head) return;
  push_list(tokens.end_with(new_eof(_ctx.short_arena(), tokens.head)));
}

Token *Preprocessor::read_line(const Token *hash_tok) {
  Source &file = _sources.back();
  TokenList line;
  for (;;) {
    Token *tok = pull_file(file);
    // Eof also starts a line.
    if (tok->at_bol()) {
      file.peeked = tok;
      return line.end_with(new_eof(_ctx.short_arena(), hash_tok));
    }
    line.push_back(tok);
  }
}

Token *Preprocessor::next() {
  for (;;) {
    if (!_ready.empty()) {
      Token *queued = _ready.front();
      _ready.pop_front();
      return queued;
    }
    Token *tok = pull();
    if (tok->category == TokenCategory::Eof) {
      if (_includes.depth > 0 && _from_file) {
        pop_file();
        continue;
      }
      if (_conditionals.depth() != 0 && !_reported_unterminated) {
        _ctx.report({_main_file, {}}, Severity::Error, "unterminated conditional directive");
        _reported_unterminated = true;
      }
      return tok;
    }
    if (_from_file) {
      if (is_hash(tok)) {
        run_directive(tok);
        continue;
      }
    }
    if (is_ident(tok, "_Pragma") && run_pragma_operator(tok)) continue;
    if (try_expand(tok)) continue;
    return tok;
  }
}

bool Preprocessor::open_file(std::string_view path) {
  const auto id = load_file(VirtualFS::normalize_path(path));
  if (!id) {
    _ctx.report({}, Severity::Error, fmt::format("cannot open source file '{}'", path));
    return false;
  }
  open(id);
  return true;
}

bool Preprocessor::open_string(std::string name, std::string contents) {
  const auto id = _ctx.sources().find_or_add(std::move(name));
  if (!_ctx.sources().set_contents(id, contents)) {
    _ctx.report({}, Severity::Error, fmt::format("source '{}' was already read", _ctx.sources().name(id)));
    return false;
  }
  open(id);
  return true;
}

Token Preprocessor::next_token() { return *next(); }

bool Preprocessor::eval_const_expr(Token *line) { return evaluate_if(_ctx, read_const_expr(line)) != 0; }

Token *Preprocessor::read_defined(Token *defined_tok) {
  Token *name = pull();
  const bool has_paren = name->is_punct(Punct::LParen);
  if (has_paren) name = pull();
  const bool has_name = name->category == TokenCategory::Ident;
  if (!has_name) {
    _ctx.report(defined_tok->location, Severity::Error, "expected macro name after 'defined'");
    unpull(name);
  }
  if (has_paren) {
    if (has_name && peek()->is_punct(Punct::RParen)) pull();
    else _ctx.report(defined_tok->location, Severity::Error, "expected ')' after defined(macro)");
  }
  return make_synthetic_int(_ctx.short_arena(), defined_tok, has_name && is_defined(name->text) ? 1 : 0);
}

Token *Preprocessor::read_const_expr(Token *tok) {
  push_list(tok, nullptr, true);
  TokenList out;
  for (;;) {
    Token *t = pull();
    if (t->category == TokenCategory::Eof) break;
    if (is_ident(t, "defined")) out.push_back(read_defined(t));
    else if (!try_expand(t)) out.push_back(t);
  }
  pop_source();
  return out.end_with(new_eof(_ctx.short_arena(), tok));
}

void Preprocessor::run_line(Token *tok) {
  // The directive's own tokens keep their physical line.
  const u32 next_line = tok->display_line + 1;
  Token *line = expand_tokens(copy_line(_ctx.short_arena(), tok).tokens);
  if (!line || !line->is_category(CCategory::PPNum)) {
    _ctx.report(tok->location, Severity::Error, "expected line number in #line directive");
    return;
  }
  // The line number is a decimal digit sequence, even with a leading 0.
  u32 value = 0;
  const auto [end, err] = std::from_chars(line->text.data(), line->text.data() + line->text.size(), value);
  if (err != std::errc{} || end != line->text.data() + line->text.size() || value > 2147483647) {
    _ctx.report(line->location, Severity::Error, "invalid line number in #line directive");
    return;
  }
  _line_map.delta = static_cast<i64>(value) - next_line;
  const Token *file = line->next;
  if (file && file->category == TokenCategory::String && file->encoding() == LiteralEncoding::None)
    _line_map.display_file = _ctx.sources().find_or_add(std::string(file->decoded_str));
}

Token *Preprocessor::read_pragma_string(TokenList &taken) {
  // Takes the next token unless it is Eof, and returns it only if it satisfies the test.
  const auto take = [&](bool (*fits)(const Token &)) -> Token * {
    Token *t = pull();
    if (t->category == TokenCategory::Eof) {
      unpull(t);
      return nullptr;
    }
    taken.push_back(t);
    return fits(*t) ? t : nullptr;
  };
  if (!take([](const Token &t) { return t.is_punct(Punct::LParen); })) return nullptr;
  Token *str = take([](const Token &t) { return t.category == TokenCategory::String; });
  if (!str || !take([](const Token &t) { return t.is_punct(Punct::RParen); })) return nullptr;
  return str;
}

bool Preprocessor::run_pragma_operator(Token *tok) {
  TokenList taken;
  const Token *str = read_pragma_string(taken);
  if (!str) {
    _ctx.report(tok->location, Severity::Error, "_Pragma takes a parenthesized string literal");
    refeed(taken);
    return false;
  }
  const std::string text = destringize(str);

  Token *site = tok->origin ? tok->origin : tok;
  Token *head = _lexer.tokenize(text, _ctx.short_arena()).head;
  for (Token *t = head; t->category != TokenCategory::Eof; t = t->next) {
    t->location = tok->location;
    t->display_line = site->display_line;
    t->display_file = site->display_file;
    t->origin = site;
  }
  head->set_flag(lex::TokenFlag::AtBol);
  // The pragma ends its line. A # after it did not start a line, so it must not start a directive.
  if (Token *after = peek(); !after->is_punct(Punct::Hash)) after->set_flag(lex::TokenFlag::AtBol);
  run_directive_line(head, head->next);
  return true;
}

} // namespace pepp::tc::c
