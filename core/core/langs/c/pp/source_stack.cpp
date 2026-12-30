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
#include <algorithm>
#include <stdexcept>
#include <utility>
#include "core/langs/c/context.hpp"
#include "core/langs/c/pp/macro.hpp"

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

Token *SourceStack::FileSource::read(bts::ObjectArena &arena) {
  if (const auto tok = std::exchange(pushback, std::nullopt)) return arena.make<Token>(*tok);
  return lexer->next_token();
}

SourceStack::FileSource &SourceStack::top_file() { return std::get<FileSource>(_sources.back()); }

void SourceStack::push_file(support::SourceFileID file) {
  auto lexer = std::make_unique<Lexer>(_ctx);
  lexer->open(file);
  _sources.emplace_back(FileSource{.lexer = std::move(lexer), .saved_search_index = _search_index});
}

void SourceStack::push_tokens(std::span<Token> tokens, PushOptions options) {
  _sources.emplace_back(ListSource{.tokens = tokens, .disable_macro_expansion = options.disable_macro_expansion});
}

void SourceStack::push_expansion(std::span<Token> tokens, Macro &macro) {
  _sources.emplace_back(ListSource{.tokens = tokens, .macro = &macro});
  macro.disabled = true;
  ++_disabled_macro_count;
}

void SourceStack::pop_tokens() {
  const auto *list = _sources.empty() ? nullptr : std::get_if<ListSource>(&_sources.back());
  if (!list || !list->is_exhausted()) throw std::logic_error("No exhausted list at the top of the source stack");
  pop();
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

void SourceStack::pop_exhausted_lists() {
  const auto is_exhausted = [](const auto &source) {
    const auto *list = std::get_if<ListSource>(&source);
    return list && list->is_exhausted();
  };
  while (!_sources.empty() && is_exhausted(_sources.back())) pop();
}

Token *SourceStack::read_text_token(FileSource &file) {
  const bool is_checked = file.pushback.has_value();
  Token *tok = file.read(_ctx.short_arena());
  if (!is_checked) check_variadic_identifiers(_ctx, std::span(tok, 1));
  return tok;
}

SourceStack::InputToken SourceStack::read() {
  pop_exhausted_lists();
  if (auto *file = std::get_if<FileSource>(&_sources.back()))
    return {.tok = read_text_token(*file), .is_from_file = true};
  auto &list = std::get<ListSource>(_sources.back());
  Token *tok = &list.tokens[list.index++];
  // An occurrence of a disabled macro stays ineligible after the replacement list ends.
  if (_disabled_macro_count != 0 && tok->category == TokenCategory::Identifier) {
    const Macro *macro = _macros.find(*tok);
    if (macro && macro->disabled) tok->set_dont_expand();
  }
  return {.tok = tok, .is_from_file = false, .disable_macro_expansion = list.disable_macro_expansion};
}

void SourceStack::release_tokens() {
  pop_exhausted_lists();
  const auto is_file = [](const auto &source) { return std::holds_alternative<FileSource>(source); };
  if (std::ranges::all_of(_sources, is_file)) _ctx.reset_short();
}

Token *SourceStack::peek() {
  const InputToken input = read();
  put_back(input);
  // Callers set flags on the pending token, so return the stored copy.
  return input.is_from_file ? &*top_file().pushback : input.tok;
}

void SourceStack::put_back(const InputToken &input) {
  if (input.is_from_file) top_file().pushback = *input.tok;
  else --std::get<ListSource>(_sources.back()).index;
}

void SourceStack::add_space_to_next() {
  const auto pending_token = [&](auto &source) -> Token * {
    if (auto *list = std::get_if<ListSource>(&source))
      return list->is_exhausted() ? nullptr : &list->tokens[list->index];
    auto &file = std::get<FileSource>(source);
    if (!file.pushback) file.pushback = *read_text_token(file);
    return &*file.pushback;
  };
  Token *next = nullptr;
  // Leave exhausted lists in place, since popping one re-enables its macro.
  for (auto it = _sources.rbegin(); !next && it != _sources.rend(); ++it) next = pending_token(*it);
  if (next && !next->at_bol()) next->set_flag(lex::TokenFlag::HasSpace);
}

Token *SourceStack::read_file_token() {
  auto &file = top_file();
  Token *tok = file.read(_ctx.short_arena());
  if (tok->is_eof()) file.pushback = *tok;
  return tok;
}

void SourceStack::reinject(std::span<const Token> tokens) {
  if (tokens.empty()) return;
  push_tokens(_ctx.short_arena().copy_array(tokens));
}

std::span<Token> SourceStack::read_line() {
  FileSource &file = top_file();
  std::vector<Token> line;
  Token *tok = file.read(_ctx.short_arena());
  // Eof also starts a line.
  for (; !tok->at_bol(); tok = file.read(_ctx.short_arena())) line.push_back(*tok);
  file.pushback = *tok;
  return _ctx.short_arena().copy_array(std::span<const Token>(line));
}

} // namespace pepp::tc::c
