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
#include <algorithm>
#include <filesystem>
#include <optional>
#include <utility>
#include "core/langs/c/vfs.hpp"

namespace pepp::tc::c {
namespace {

using lex::TokenCategory;

constexpr u32 MAX_INCLUDE_DEPTH = 200;

// Returns the normalized VFS path of a match in one directory.
std::optional<std::string> find_header_in(const VirtualFS &vfs, const std::filesystem::path &header,
                                          const std::filesystem::path &dir) {
  auto candidate = (dir / header).lexically_normal().generic_string();
  if (!vfs.exists(candidate)) return std::nullopt;
  return candidate;
}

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

std::optional<Preprocessor::HeaderName> Preprocessor::read_header_name(SpanCursor &cursor) {
  const Token &tok = cursor.peek();
  // A quoted header name is not a string literal, so a backslash in it does not start an escape sequence. The lexer
  // marks the token invalid if a backslash looks like a malformed escape (e.g., "dir\x.h").
  const bool quoted = (tok.category == TokenCategory::String && tok.encoding() == LiteralEncoding::None) ||
                      tok.category == TokenCategory::Invalid;
  if (quoted && tok.text.size() >= 2 && tok.text.starts_with('"') && tok.text.ends_with('"')) {
    cursor.advance();
    return HeaderName{std::string(tok.text.substr(1, tok.text.size() - 2)), false};
  }
  if (!match(cursor, Punct::LAngle)) return std::nullopt;
  std::string path;
  while (!cursor.at_end() && !cursor.peek().is_punct(Punct::RAngle)) {
    const Token &part = cursor.advance();
    if (!path.empty() && part.has_space()) path.push_back(' ');
    path.append(part.text);
  }
  if (!match(cursor, Punct::RAngle)) return std::nullopt;
  return HeaderName{std::move(path), true};
}

std::optional<Preprocessor::HeaderName> Preprocessor::read_expanded_header(std::span<Token> tokens) {
  SpanCursor expanded(expand_tokens(_ctx.short_arena().copy_array(std::span<const Token>(tokens))), {});
  return read_header_name(expanded);
}

std::optional<Preprocessor::HeaderName> Preprocessor::read_include_header(SpanCursor &cursor) {
  SpanCursor start = cursor;
  if (auto header = read_header_name(cursor)) return header;
  // Computed #include: macro-expand the line and retry.
  cursor = start;
  auto header = read_expanded_header(cursor.rest());
  cursor.skip(cursor.rest().size());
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
  // The main file has no search directory, so #include_next acts as #include there.
  const bool is_continuing = is_next && _includes.depth > 0;
  if (!is_angled && !is_continuing) {
    const auto includer_path = includer ? _ctx.sources().name(includer) : std::string_view{};
    const auto includer_dir = std::filesystem::path(VirtualFS::normalize_path(includer_path)).parent_path();
    if (auto found = find_header_in(vfs, header_path, includer_dir))
      return ResolvedHeader{std::move(*found), std::nullopt};
  }
  const auto &dirs = _ctx.options().include_dirs;
  const std::size_t start = is_continuing && _includes.search_index ? *_includes.search_index + 1 : 0;
  for (std::size_t i = start; i < dirs.size(); ++i) {
    if (is_angled && dirs[i].quote_only) continue;
    if (auto found = find_header_in(vfs, header_path, VirtualFS::normalize_path(dirs[i].path)))
      return ResolvedHeader{std::move(*found), i};
  }
  return std::nullopt;
}

void Preprocessor::enter_include(Token *directive_tok, const ResolvedHeader &header) {
  const std::string normalized = VirtualFS::normalize_path(header.path);
  if (_includes.pragma_once.contains(normalized)) return;
  if (_includes.depth >= MAX_INCLUDE_DEPTH) {
    report_error(_ctx, {directive_tok->location, PPNullaryError::IncludeDepthExceeded});
    return;
  }
  const auto id = load_file(normalized);
  if (!id) {
    report_error(_ctx, {directive_tok->location, PPUnaryError::CannotOpenInclude, header.path});
    return;
  }
  push_file(id, _includes.search_index);
  _includes.search_index = header.search_index;
  ++_includes.depth;
}

} // namespace pepp::tc::c
