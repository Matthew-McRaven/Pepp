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

#include "core/langs/c/pp/header_search.hpp"
#include <filesystem>
#include <string_view>
#include <utility>
#include "core/io/in_memory_filesystem_provider.hpp"
#include "core/langs/c/context.hpp"

namespace pepp::tc::c {

using lex::TokenCategory;

std::optional<HeaderName> read_header_name(SpanCursor &cursor) {
  auto trial = cursor;
  const Token &tok = trial.peek();
  // Preserve raw backslashes even when the lexer marks a quoted token invalid (e.g., "dir\x.h").
  const bool quoted = (tok.category == TokenCategory::StringLiteral && tok.encoding() == LiteralEncoding::None) ||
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

namespace {
// Returns the path in the form used to index the virtual filesystem.
std::filesystem::path normalized_path(std::string_view path) {
  return bts::InMemoryFilesystemProvider::normalize_path(path);
}
} // namespace

std::optional<ResolvedHeader> resolve_header(const CompileContext &ctx, const HeaderName &header, bool is_next,
                                             support::SourceFileID includer, bool is_main_file,
                                             std::optional<std::size_t> search_index) {
  if (header.path.empty()) return std::nullopt;
  const auto &vfs = ctx.vfs();
  const auto find_header = [&vfs](const std::filesystem::path &candidate,
                                  std::optional<std::size_t> directory_index) -> std::optional<ResolvedHeader> {
    auto path = candidate.lexically_normal().generic_string();
    auto contents = vfs.read_file(path);
    if (!contents) return std::nullopt;
    return ResolvedHeader{std::move(path), directory_index, std::move(contents)};
  };
  const auto header_path = normalized_path(header.path);
  if (header_path.is_absolute()) return find_header(header_path, std::nullopt);
  // The main file has no search directory, so #include_next acts as #include there.
  const bool is_continuing = is_next && !is_main_file;
  if (!header.is_angled && !is_continuing) {
    const auto includer_path = includer ? ctx.sources().name(includer) : std::string_view{};
    const auto includer_dir = normalized_path(includer_path).parent_path();
    if (auto found = find_header(includer_dir / header_path, std::nullopt)) return found;
  }
  const auto &dirs = ctx.options().include_dirs;
  const std::size_t start = is_continuing && search_index ? *search_index + 1 : 0;
  for (std::size_t i = start; i < dirs.size(); ++i) {
    if (header.is_angled && dirs[i].quote_only) continue;
    if (auto found = find_header(normalized_path(dirs[i].path) / header_path, i)) return found;
  }
  return std::nullopt;
}

} // namespace pepp::tc::c
