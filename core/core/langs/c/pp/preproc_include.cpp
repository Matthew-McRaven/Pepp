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

#include <filesystem>
#include <optional>
#include <utility>
#include "core/langs/c/pp/preproc.hpp"
#include "core/langs/c/vfs.hpp"

namespace pepp::tc::c {
namespace {

using lex::TokenCategory;

constexpr u32 MAX_INCLUDE_DEPTH = 200;

support::SourceFileID register_file(support::SourceFileTable &sources, const std::string &path, std::string_view text) {
  const auto id = sources.find_or_add(path);
  sources.set_contents(id, text);
  return id;
}

struct HeaderName {
  std::string path;
  bool is_angled;
};

// Advance the cursor only after reading a complete header name.
std::optional<HeaderName> read_header_name(SpanCursor &cursor) {
  auto trial = cursor;
  const Token &tok = trial.peek();
  // A quoted header name is not a string literal, so a backslash in it does not start an escape sequence. The lexer
  // marks the token invalid if a backslash looks like a malformed escape (e.g., "dir\x.h").
  const bool quoted = (tok.category == TokenCategory::String && tok.encoding() == LiteralEncoding::None) ||
                      tok.category == TokenCategory::Invalid;
  if (quoted && tok.text.size() >= 2 && tok.text.starts_with('"') && tok.text.ends_with('"')) {
    auto path = std::string(tok.text.substr(1, tok.text.size() - 2));
    cursor.advance();
    return HeaderName{std::move(path), false};
  }
  if (!match(trial, Punct::LAngle)) return std::nullopt;
  std::string path;
  while (!trial.at_end() && !trial.peek().is_punct(Punct::RAngle)) {
    const Token &part = trial.advance();
    if (!path.empty() && part.has_space()) path.push_back(' ');
    path.append(part.text);
  }
  if (!match(trial, Punct::RAngle)) return std::nullopt;
  cursor = trial;
  return HeaderName{std::move(path), true};
}

} // namespace

support::SourceFileID Preprocessor::load_file(const std::string &normalized) {
  auto &sources = _ctx.sources();
  if (auto id = sources.find(normalized); id && sources.has_contents(id)) return id;
  const auto contents = _ctx.vfs().read(normalized);
  if (!contents) return {};
  return register_file(sources, normalized, *contents);
}

void Preprocessor::run_include(Token *hash_tok, SpanCursor &cursor, bool is_next) {
  auto header = read_header_name(cursor);
  if (!header) {
    SpanCursor expanded(expand_tokens(_ctx.short_arena().copy_array(std::span<const Token>(cursor.rest()))), {});
    header = read_header_name(expanded);
  }
  if (!header) return report_error(_ctx, {*hash_tok, PPNullaryError::ExpectedIncludeFilename});
  const auto resolved = resolve_header(header->path, header->is_angled, hash_tok->location.file, is_next);
  if (!resolved) return report_error(_ctx, {*hash_tok, PPUnaryError::HeaderNotFound, header->path});
  enter_include(hash_tok, *resolved);
}

Token *Preprocessor::has_include(Token *name, std::span<Token> call, bool is_next) {
  SpanCursor cursor(call, name->location);
  cursor.advance();
  if (!match(cursor, Punct::LParen)) {
    report_error(_ctx, {*name, PPUnaryError::ExpectedLParenAfter, name->text});
    return make_synthetic_int(_ctx.short_arena(), *name, 0);
  }
  auto header = read_header_name(cursor);
  if (!header) {
    const auto prefix = scan_balanced_prefix(cursor.rest(), CommaHandling::Keep);
    SpanCursor expanded(expand_tokens(_ctx.short_arena().copy_array(prefix.tokens)), {});
    header = read_header_name(expanded);
    cursor.skip(prefix.tokens.size());
  }
  if (!match(cursor, Punct::RParen))
    report_error(_ctx, {*name, PPUnaryError::ExpectedRParenAfterOperand, name->text});
  const auto site_file = _ctx.locations().root_location(*name).file;
  const bool found = header && resolve_header(header->path, header->is_angled, site_file, is_next);
  return make_synthetic_int(_ctx.short_arena(), *name, found ? 1 : 0);
}

std::optional<Preprocessor::ResolvedHeader> Preprocessor::resolve_header(std::string_view header, bool is_angled,
                                                                         support::SourceFileID includer, bool is_next) {
  if (header.empty()) return std::nullopt;
  const auto find_header = [this](const std::filesystem::path &candidate,
                                 std::optional<std::size_t> search_index) -> std::optional<ResolvedHeader> {
    auto path = candidate.lexically_normal().generic_string();
    auto contents = _ctx.vfs().read(path);
    if (!contents) return std::nullopt;
    return ResolvedHeader{std::move(path), search_index, std::move(contents)};
  };
  const std::filesystem::path header_path(VirtualFS::normalize_path(header));
  if (header_path.is_absolute()) return find_header(header_path, std::nullopt);
  // The main file has no search directory, so #include_next acts as #include there.
  const bool is_continuing = is_next && _includes.depth > 0;
  if (!is_angled && !is_continuing) {
    const auto includer_path = includer ? _ctx.sources().name(includer) : std::string_view{};
    const auto includer_dir = std::filesystem::path(VirtualFS::normalize_path(includer_path)).parent_path();
    if (auto found = find_header(includer_dir / header_path, std::nullopt)) return found;
  }
  const auto &dirs = _ctx.options().include_dirs;
  const std::size_t start = is_continuing && _includes.search_index ? *_includes.search_index + 1 : 0;
  for (std::size_t i = start; i < dirs.size(); ++i) {
    if (is_angled && dirs[i].quote_only) continue;
    if (auto found = find_header(std::filesystem::path(VirtualFS::normalize_path(dirs[i].path)) / header_path, i))
      return found;
  }
  return std::nullopt;
}

void Preprocessor::enter_include(Token *directive_tok, const ResolvedHeader &header) {
  if (_includes.pragma_once.contains(header.path)) return;
  if (_includes.depth >= MAX_INCLUDE_DEPTH) {
    report_error(_ctx, {*directive_tok, PPNullaryError::IncludeDepthExceeded});
    return;
  }
  const auto id = register_file(_ctx.sources(), header.path, *header.contents);
  _sources.push_file(id, _includes.search_index);
  _includes.search_index = header.search_index;
  ++_includes.depth;
}

} // namespace pepp::tc::c
