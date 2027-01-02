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

#include <algorithm>
#include <iterator>
#include "core/langs/c/context.hpp"
#include "core/langs/c/pp/directive_processor.hpp"
#include "core/langs/c/pp/embed_parameters.hpp"
#include "core/langs/c/pp/header_search.hpp"
#include "core/langs/c/pp/source_stack.hpp"

namespace pepp::tc::c {
namespace {

// GCC's default. C23 5.2.4.1p1 requires at least 15.
constexpr u32 max_include_depth = 200;

// Returns the token standing for the bytes of a resource (C23 6.10.3.1p10), located at the directive's '#'.
Token make_embed_token(const Token &hash, std::string_view path, std::string_view bytes) {
  Token token = hash;
  token.category = lex::category_of(Category::Embed);
  token.text = path;
  token.decoded_str = bytes;
  return token;
}

// Only the first token of an expanded clause starts a line, and it takes no leading space.
void start_line(std::span<Token> tokens) {
  for (auto &tok : tokens) tok.set_flag(lex::TokenFlag::AtBol, false);
  if (tokens.empty()) return;
  tokens.front().set_flag(lex::TokenFlag::AtBol);
  tokens.front().set_flag(lex::TokenFlag::HasSpace, false);
}

} // namespace

std::optional<HeaderName> DirectiveProcessor::read_header_operand(SpanCursor &cursor) {
  if (auto header = read_header_name(cursor)) return header;
  const auto expanded = _expand(cursor.rest(), ExpansionMode::Ordinary);
  SpanCursor expanded_cursor(_ctx.short_arena().copy_array(std::span<const Token>(expanded)), cursor.location());
  auto header = read_header_name(expanded_cursor);
  if (header) cursor = expanded_cursor;
  return header;
}

std::optional<ResolvedHeader> DirectiveProcessor::resolve_directive_header(const Token &hash, const HeaderName &header,
                                                                           bool is_next) {
  const bool is_main_file = _sources.include_depth() == 0;
  return resolve_header(_ctx, header, is_next, hash.location.file, is_main_file, _sources.search_index());
}

support::SourceFileID DirectiveProcessor::add_dependency(const Token &hash, const ResolvedHeader &header) {
  const auto id = _ctx.sources().find_or_add(header.path, header.contents);
  const bool in_system_dir = header.search_index && _ctx.options().include_dirs[*header.search_index].is_system;
  _dependencies.add(id, in_system_dir || _dependencies.is_system(hash.location.file));
  return id;
}

void DirectiveProcessor::enter_include(const Token &hash, const ResolvedHeader &header) {
  const auto id = add_dependency(hash, header);
  if (_pragma_once.contains(header.path)) return;
  if (_sources.include_depth() >= max_include_depth) {
    report_error(_ctx, {hash, PPNullaryError::IncludeDepthExceeded});
    return;
  }
  _sources.enter_include(id, header.search_index);
}

void DirectiveProcessor::run_include(const Token &hash, SpanCursor &cursor, bool is_next) {
  const auto header = read_header_operand(cursor);
  if (!header) return report_error(_ctx, {hash, PPNullaryError::ExpectedIncludeFilename});
  check_end_of_line(is_next ? "include_next" : "include", cursor);
  const auto resolved = resolve_directive_header(hash, *header, is_next);
  if (!resolved) return report_error(_ctx, {hash, PPUnaryError::HeaderNotFound, header->path});
  enter_include(hash, *resolved);
}

std::optional<u64> DirectiveProcessor::evaluate_embed_limit(std::span<Token> clause) {
  const auto error_count = _ctx.error_count();
  const PPValue limit = evaluate_operands(between_parentheses(clause), clause.back());
  if (_ctx.error_count() != error_count) return std::nullopt;
  else if (limit.is_negative()) {
    report_error(_ctx, {clause[1], PPNullaryError::NegativeEmbedOperand});
    return std::nullopt;
  }
  return limit.bits;
}

std::vector<Token> DirectiveProcessor::expand_parameter_clause(std::optional<std::span<Token>> clause) {
  if (!clause) return {};
  return _expand(between_parentheses(*clause), ExpansionMode::Ordinary);
}

std::vector<Token> DirectiveProcessor::expand_embed(const Token &hash, std::string_view path, std::string_view bytes,
                                                    const EmbedParameters &parameters) {
  // An empty resource expands to if_empty alone (C23 6.10.3.1p5, 6.10.3.5p1), with prefix and suffix ignored
  // (C23 6.10.3.3p2, 6.10.3.4p3).
  if (bytes.empty()) return expand_parameter_clause(parameters.if_empty);
  auto tokens = expand_parameter_clause(parameters.prefix);
  tokens.push_back(make_embed_token(hash, path, bytes));
  std::ranges::copy(expand_parameter_clause(parameters.suffix), std::back_inserter(tokens));
  return tokens;
}

std::optional<std::span<Token>> DirectiveProcessor::run_embed(const Token &hash, SpanCursor &cursor) {
  const Token &operand = cursor.at_end() ? hash : cursor.peek();
  const auto header = read_header_operand(cursor);
  if (!header) {
    report_error(_ctx, {hash, PPNullaryError::ExpectedEmbedFilename});
    return std::nullopt;
  }
  const bool is_next = false;
  const auto resolved = resolve_directive_header(hash, *header, is_next);
  if (!resolved) {
    report_error(_ctx, {operand, PPUnaryError::ResourceNotFound, header->path});
    return std::nullopt;
  }
  const auto parameters = read_embed_parameters(cursor);
  if (!parameters) {
    report_error(_ctx, parameters.error());
    return std::nullopt;
  }
  const auto id = add_dependency(hash, *resolved);
  std::string_view bytes = _ctx.sources().contents(id);
  if (parameters->limit) {
    const auto limit = evaluate_embed_limit(*parameters->limit);
    if (!limit) return std::nullopt;
    else if (*limit < bytes.size()) bytes = bytes.substr(0, static_cast<std::size_t>(*limit));
  }
  const auto expanded = expand_embed(hash, _ctx.sources().name(id), bytes, *parameters);
  if (expanded.empty()) return std::nullopt;
  const auto tokens = _ctx.short_arena().copy_array(std::span<const Token>(expanded));
  start_line(tokens);
  return tokens;
}

} // namespace pepp::tc::c
