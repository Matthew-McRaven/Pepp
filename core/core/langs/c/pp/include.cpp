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
#include <filesystem>
#include <optional>
#include <utility>
#include "fmt/format.h"

namespace pepp::tc::c {
namespace {

using lex::TokenCategory;

constexpr u32 MAX_INCLUDE_DEPTH = 200;

} // namespace

support::SourceFileID Preprocessor::load_file(const std::string &normalized) {
  auto &sources = _ctx.sources();
  if (auto id = sources.find(normalized); id && sources.has_contents(id)) return id;
  auto contents = _ctx.vfs().read(normalized);
  if (!contents) return {};
  auto id = sources.find_or_add(normalized);
  sources.set_contents(id, *contents);
  return id;
}

Preprocessor::HeaderName Preprocessor::read_include_header(Token *tok) {
  if (!tok || tok->category == TokenCategory::Eof || tok->at_bol()) return {.next = tok};
  // A quoted header name is not a string literal, so a backslash in it does not start an escape sequence. The lexer
  // marks the token invalid if a backslash looks like a malformed escape (e.g., "dir\x.h").
  const bool quoted = (tok->category == TokenCategory::String && tok->encoding() == LiteralEncoding::None) ||
                      tok->category == TokenCategory::Invalid;
  if (quoted && tok->text.size() >= 2 && tok->text.starts_with('"') && tok->text.ends_with('"'))
    return {std::string(tok->text.substr(1, tok->text.size() - 2)), false, tok->next};
  if (tok->is_punct(Punct::LAngle)) {
    std::string path;
    tok = tok->next;
    while (tok && tok->category != TokenCategory::Eof && !tok->at_bol() && !tok->is_punct(Punct::RAngle)) {
      if (!path.empty() && tok->has_space()) path.push_back(' ');
      path.append(tok->text);
      tok = tok->next;
    }
    if (!tok || !tok->is_punct(Punct::RAngle)) return {.next = skip_line(tok)};
    return {std::move(path), true, tok->next};
  }
  // Computed #include: macro-expand the line and retry.
  const auto [line, next] = copy_line(_ctx.short_arena(), tok);
  HeaderName header = read_include_header(expand_tokens(line));
  header.next = next;
  return header;
}

std::optional<Preprocessor::ResolvedHeader> Preprocessor::resolve_header(std::string_view header, bool is_angled,
                                                                         support::SourceFileID includer, bool is_next) {
  if (header.empty()) return std::nullopt;
  const auto &vfs = _ctx.vfs();
  const std::filesystem::path header_path(VirtualFS::normalize_path(header));
  if (header_path.is_absolute()) {
    auto path = header_path.generic_string();
    if (!vfs.exists(path)) return std::nullopt;
    return ResolvedHeader{std::move(path), std::nullopt};
  }
  auto try_dir = [&](const std::filesystem::path &dir) -> std::optional<std::string> {
    auto candidate = (dir / header_path).lexically_normal().generic_string();
    return vfs.exists(candidate) ? std::optional<std::string>(std::move(candidate)) : std::nullopt;
  };

  // The main file has no search directory, so #include_next acts as #include there.
  const bool is_continuing = is_next && _includes.depth > 0;
  if (!is_angled && !is_continuing) {
    const auto includer_path = includer ? _ctx.sources().name(includer) : std::string_view{};
    const auto includer_dir = std::filesystem::path(VirtualFS::normalize_path(includer_path)).parent_path();
    if (auto found = try_dir(includer_dir)) return ResolvedHeader{std::move(*found), std::nullopt};
  }
  const auto &dirs = _ctx.options().include_dirs;
  const std::size_t start = is_continuing && _includes.search_index ? *_includes.search_index + 1 : 0;
  for (std::size_t i = start; i < dirs.size(); ++i) {
    if (is_angled && dirs[i].quote_only) continue;
    if (auto found = try_dir(VirtualFS::normalize_path(dirs[i].path))) return ResolvedHeader{std::move(*found), i};
  }
  return std::nullopt;
}

Token *Preprocessor::include_file(Token *directive_tok, const ResolvedHeader &header) {
  const std::string_view path = header.path;
  const std::string normalized = VirtualFS::normalize_path(path);
  if (_includes.pragma_once.contains(normalized)) return new_eof(_ctx.short_arena(), directive_tok);
  if (_includes.depth >= MAX_INCLUDE_DEPTH) {
    _ctx.report(directive_tok->location, Severity::Error, "maximum #include nesting depth exceeded");
    return new_eof(_ctx.short_arena(), directive_tok);
  }

  const auto id = load_file(normalized);
  if (!id) {
    _ctx.report(directive_tok->location, Severity::Error, fmt::format("cannot open included file '{}'", path));
    return new_eof(_ctx.short_arena(), directive_tok);
  }
  const LineMap saved_line_map = _line_map;
  const auto saved_search_index = _includes.search_index;
  _line_map = {};
  _includes.search_index = header.search_index;

  ++_includes.depth;
  auto raw = _lexer.tokenize(id);
  Token *included = preprocess_tokens(raw.head).head;
  --_includes.depth;

  _line_map = saved_line_map;
  _includes.search_index = saved_search_index;
  return included;
}

} // namespace pepp::tc::c
