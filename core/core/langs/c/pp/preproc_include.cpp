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
#include "core/langs/c/pp/preproc.hpp"
#include "core/langs/c/pp/token_util.hpp"
#include "core/langs/c/vfs.hpp"

namespace pepp::tc::c {
namespace {

constexpr u32 MAX_INCLUDE_DEPTH = 200;

support::SourceFileID register_file(support::SourceFileTable &sources, const std::string &path, std::string_view text) {
  const auto id = sources.find_or_add(path);
  sources.set_contents(id, text);
  return id;
}

} // namespace

support::SourceFileID Preprocessor::load_file(const std::string &normalized) {
  auto &sources = _ctx.sources();
  if (auto id = sources.find(normalized); id && sources.has_contents(id)) return id;
  const auto contents = _ctx.vfs().read(normalized);
  if (!contents) return {};
  return register_file(sources, normalized, *contents);
}

void DirectiveProcessor::run_include(const Token &hash, SpanCursor &cursor, bool is_next) {
  auto header = read_header_name(cursor);
  if (!header) {
    auto operands = _ctx.short_arena().copy_array(std::span<const Token>(cursor.rest()));
    auto tokens = _expand(operands, ExpansionMode::Ordinary);
    SpanCursor expanded(tokens, {});
    header = read_header_name(expanded);
  }
  if (!header) return report_error(_ctx, {hash, PPNullaryError::ExpectedIncludeFilename});
  const bool is_main_file = _sources.include_depth() == 0;
  const auto resolved =
      resolve_header(_ctx, *header, is_next, hash.location.file, is_main_file, _sources.search_index());
  if (!resolved) return report_error(_ctx, {hash, PPUnaryError::HeaderNotFound, header->path});
  enter_include(hash, *resolved);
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
    auto tokens = expand_bounded(_ctx.short_arena().copy_array(prefix.tokens), ExpansionMode::Ordinary);
    SpanCursor expanded(tokens, {});
    header = read_header_name(expanded);
    cursor.skip(prefix.tokens.size());
  }
  if (!match(cursor, Punct::RParen))
    report_error(_ctx, {*name, PPUnaryError::ExpectedRParenAfterOperand, name->text});
  const auto expansion_file = _ctx.locations().expansion_location(*name).file;
  const bool is_main_file = _sources.include_depth() == 0;
  const bool found = header && resolve_header(_ctx, *header, is_next, expansion_file, is_main_file, _sources.search_index());
  return make_synthetic_int(_ctx.short_arena(), *name, found ? 1 : 0);
}

void DirectiveProcessor::enter_include(const Token &hash, const ResolvedHeader &header) {
  if (_pragma_once.contains(header.path)) return;
  if (_sources.include_depth() >= MAX_INCLUDE_DEPTH) {
    report_error(_ctx, {hash, PPNullaryError::IncludeDepthExceeded});
    return;
  }
  const auto id = register_file(_ctx.sources(), header.path, *header.contents);
  _sources.enter_include(id, header.search_index);
}

} // namespace pepp::tc::c
