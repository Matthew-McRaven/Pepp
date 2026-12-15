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
#include "core/langs/c/pp/source_stack.hpp"
#include <stdexcept>
#include <utility>
#include "core/langs/c/context.hpp"
#include "core/langs/c/pp/macro.hpp"
#include "core/langs/c/pp/token_util.hpp"

namespace pepp::tc::c {

using lex::TokenCategory;

SourceStack::SourceStack(CompileContext &ctx, MacroTable &macros) : _ctx(ctx), _macros(macros) {}

void SourceStack::open(support::SourceFileID file) {
  while (!_sources.empty()) pop();
  _main_file = file;
  _base_file = _ctx.sources().name(file);
  _search_index.reset();
  push_file(file);
}

void SourceStack::enter_include(support::SourceFileID file, std::optional<std::size_t> search_index) {
  push_file(file);
  _search_index = search_index;
  ++_include_depth;
}

void SourceStack::leave_include() {
  if (_include_depth == 0 || !std::holds_alternative<FileSource>(_sources.back()))
    throw std::logic_error("No included file at the top of the source stack");
  pop();
}

Token *SourceStack::FileSource::read() {
  if (Token *tok = std::exchange(pushback, nullptr)) return tok;
  return lexer->next_token();
}

SourceStack::FileSource &SourceStack::top_file() { return std::get<FileSource>(_sources.back()); }

void SourceStack::push_file(support::SourceFileID file) {
  auto lexer = std::make_unique<Lexer>(_ctx);
  lexer->open(file);
  _sources.emplace_back(FileSource{.lexer = std::move(lexer), .saved_search_index = _search_index});
}

void SourceStack::push_list(ListSource::Mode mode, std::span<Token> tokens, Macro *macro) {
  _sources.emplace_back(ListSource{.mode = mode, .tokens = tokens, .macro = macro});
}

void SourceStack::push_tokens(std::span<Token> tokens) {
  push_list(ListSource::Mode::Ordinary, tokens);
}

void SourceStack::push_expansion(std::span<Token> tokens, Macro &macro) {
  push_list(ListSource::Mode::Ordinary, tokens, &macro);
  macro.disabled = true;
  ++_disabled_macro_count;
}

void SourceStack::begin_bounded(std::span<Token> list) {
  push_list(ListSource::Mode::Bounded, list);
}

void SourceStack::finish_bounded() {
  const auto *list = _sources.empty() ? nullptr : std::get_if<ListSource>(&_sources.back());
  if (!list || list->mode != ListSource::Mode::Bounded || !list->eof)
    throw std::logic_error("No bounded EOF at the top of the source stack");
  pop();
}

void SourceStack::push_verbatim(std::span<Token> list) {
  push_list(ListSource::Mode::Verbatim, list);
}

void SourceStack::pop() {
  const auto &source = _sources.back();
  if (const auto *list = std::get_if<ListSource>(&source)) {
    if (list->macro) {
      list->macro->disabled = false;
      --_disabled_macro_count;
    }
  } else if (_include_depth > 0) {
    _search_index = std::get<FileSource>(source).saved_search_index;
    --_include_depth;
  }
  _sources.pop_back();
}

SourceStack::InputToken SourceStack::read() {
  for (;;) {
    if (auto *file = std::get_if<FileSource>(&_sources.back())) return {file->read(), TokenOrigin::File};
    auto &list = std::get<ListSource>(_sources.back());
    if (Token *tok = list.read()) {
      // An occurrence of a disabled macro stays ineligible after the replacement list ends.
      if (_disabled_macro_count != 0 && tok->category == TokenCategory::Ident) {
        const Macro *macro = _macros.find(*tok);
        if (macro && macro->disabled) tok->set_dont_expand();
      }
      return {tok, list.mode == ListSource::Mode::Verbatim ? TokenOrigin::Verbatim : TokenOrigin::List};
    }
    if (list.mode == ListSource::Mode::Bounded) {
      if (!list.eof) list.eof = _ctx.short_arena().make<Token>(eof_token());
      return {list.eof, TokenOrigin::BoundedEof};
    }
    pop();
  }
}

Token *SourceStack::peek() {
  const InputToken input = read();
  put_back(input);
  return input.tok;
}

void SourceStack::put_back(const InputToken &input) {
  if (input.origin == TokenOrigin::File) top_file().pushback = input.tok;
  else if (input.origin != TokenOrigin::BoundedEof) --std::get<ListSource>(_sources.back()).index;
}

Token *SourceStack::read_file_token() {
  auto &file = top_file();
  Token *tok = file.read();
  if (tok->is_eof()) file.pushback = tok;
  return tok;
}

void SourceStack::replay(std::span<const Token> tokens) {
  if (tokens.empty()) return;
  push_tokens(_ctx.short_arena().copy_array(tokens));
}

std::span<Token> SourceStack::read_line() {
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

} // namespace pepp::tc::c
