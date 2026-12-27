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
#include "core/io/vfs.hpp"
#include "core/langs/c/pp/embed_parameters.hpp"
#include "core/langs/c/pp/header_search.hpp"
#include "core/langs/c/pp/preproc.hpp"
#include "core/langs/c/pp/token_util.hpp"
#include "core/math/bitmanip/enums.hpp"

namespace pepp::tc::c {
namespace {

constexpr u32 MAX_INCLUDE_DEPTH = 200;

support::SourceFileID register_file(support::SourceFileTable &sources, const std::string &path,
                                    std::shared_ptr<const std::string> text) {
  const auto id = sources.find_or_add(path);
  sources.set_contents(id, std::move(text));
  return id;
}

// Returns the token standing for the bytes of a resource (C23 6.10.3.1p10), located at the directive's '#'.
Token make_embed_token(const Token &hash, std::string_view path, std::string_view bytes) {
  Token token = hash;
  token.category = lex::category_of(CCategory::Embed);
  token.text = path;
  token.decoded_str = bytes;
  return token;
}

// Clause tokens keep the flags of the directive's line, so only the first token may start a line, and it takes no
// leading space.
void start_line(std::span<Token> tokens) {
  for (auto &tok : tokens) tok.set_flag(lex::TokenFlag::AtBol, false);
  if (tokens.empty()) return;
  tokens.front().set_flag(lex::TokenFlag::AtBol);
  tokens.front().set_flag(lex::TokenFlag::HasSpace, false);
}

} // namespace

support::SourceFileID Preprocessor::load_file(const std::string &normalized) {
  auto &sources = _ctx.sources();
  if (auto id = sources.find(normalized); id && sources.has_contents(id)) return id;
  const auto contents = _ctx.vfs().read_file(normalized);
  if (!contents) return {};
  return register_file(sources, normalized, contents);
}

std::optional<HeaderName> DirectiveProcessor::read_header_operand(SpanCursor &cursor) {
  if (auto header = read_header_name(cursor)) return header;
  auto operands = _ctx.short_arena().copy_array(std::span<const Token>(cursor.rest()));
  const auto expanded = _expand(operands, ExpansionMode::Ordinary);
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
  const auto id = register_file(_ctx.sources(), header.path, header.contents);
  const bool in_system_dir = header.search_index && _ctx.options().include_dirs[*header.search_index].is_system;
  _dependencies.add(id, in_system_dir || _dependencies.is_system(hash.location.file));
  return id;
}

void DirectiveProcessor::run_include(const Token &hash, SpanCursor &cursor, bool is_next) {
  const auto header = read_header_operand(cursor);
  if (!header) return report_error(_ctx, {hash, PPNullaryError::ExpectedIncludeFilename});
  const auto resolved = resolve_directive_header(hash, *header, is_next);
  if (!resolved) return report_error(_ctx, {hash, PPUnaryError::HeaderNotFound, header->path});
  enter_include(hash, *resolved);
}

std::optional<std::size_t> DirectiveProcessor::evaluate_embed_limit(std::span<Token> clause) {
  const auto error_count = _ctx.error_count();
  const i64 limit = evaluate_operands(between_parentheses(clause), clause.back());
  if (_ctx.error_count() != error_count) return std::nullopt;
  else if (limit < 0) {
    report_error(_ctx, {clause[1], PPNullaryError::NegativeEmbedOperand});
    return std::nullopt;
  }
  return static_cast<std::size_t>(limit);
}

std::vector<Token> DirectiveProcessor::expand_clause(std::optional<std::span<Token>> clause) {
  if (!clause) return {};
  const auto operands = _ctx.short_arena().copy_array(std::span<const Token>(between_parentheses(*clause)));
  return _expand(operands, ExpansionMode::Ordinary);
}

std::vector<Token> DirectiveProcessor::expand_embed(const Token &hash, std::string_view path, std::string_view bytes,
                                                    const EmbedParameters &parameters) {
  // An empty resource expands to if_empty alone (C23 6.10.3.1p5, 6.10.3.5p1), with prefix and suffix ignored
  // (C23 6.10.3.3p2, 6.10.3.4p3).
  if (bytes.empty()) return expand_clause(parameters.if_empty);
  auto tokens = expand_clause(parameters.prefix);
  tokens.push_back(make_embed_token(hash, path, bytes));
  std::ranges::copy(expand_clause(parameters.suffix), std::back_inserter(tokens));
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
    bytes = bytes.substr(0, *limit);
  }
  const auto expanded = expand_embed(hash, _ctx.sources().name(id), bytes, *parameters);
  if (expanded.empty()) return std::nullopt;
  const auto tokens = _ctx.short_arena().copy_array(std::span<const Token>(expanded));
  start_line(tokens);
  return tokens;
}

std::optional<ResolvedHeader> Preprocessor::resolve_operand(const Token &name, const HeaderName &header,
                                                            bool is_next) {
  const auto expansion_file = _ctx.locations().expansion_location(name).file;
  const bool is_main_file = _sources.include_depth() == 0;
  return resolve_header(_ctx, header, is_next, expansion_file, is_main_file, _sources.search_index());
}

Token *Preprocessor::has_include(Token *name, std::span<Token> call, bool is_next) {
  SpanCursor cursor(call, name->location);
  cursor.advance();
  if (!match(cursor, Punct::LParen)) {
    report_error(_ctx, {*name, PPUnaryError::ExpectedLParenAfter, name->text});
    return make_synthetic_int(_ctx.short_arena(), *name, 0);
  }
  const auto prefix = scan_balanced_prefix(cursor.rest(), CommaHandling::Keep);
  SpanCursor operands(cursor.rest().first(prefix.tokens.size()), name->location);
  cursor.skip(prefix.tokens.size());
  const auto header = _directives.read_header_operand(operands);
  if (!operands.at_end() || !match(cursor, Punct::RParen))
    report_error(_ctx, {*name, PPUnaryError::ExpectedRParenAfterOperand, name->text});
  const bool found = header && resolve_operand(*name, *header, is_next);
  return make_synthetic_int(_ctx.short_arena(), *name, found ? 1 : 0);
}

EmbedResult Preprocessor::evaluate_has_embed(const Token &name, std::span<Token> operands) {
  SpanCursor cursor(operands, name.location);
  const auto header = _directives.read_header_operand(cursor);
  if (!header) return EmbedResult::NotFound;
  const auto parameters = read_embed_parameters(cursor);
  if (!parameters) {
    // An unknown parameter yields NotFound with no diagnostic (C23 6.10.1p7, p8). Report every other error.
    if (parameters.error().code != PPErrorCode{PPUnaryError::UnknownEmbedParameter})
      report_error(_ctx, parameters.error());
    return EmbedResult::NotFound;
  }
  bool limit_is_zero = false;
  if (parameters->limit) {
    const auto limit = _directives.evaluate_embed_limit(*parameters->limit);
    if (!limit) return EmbedResult::NotFound;
    limit_is_zero = *limit == 0;
  }
  const bool is_next = false;
  const auto resolved = resolve_operand(name, *header, is_next);
  if (!resolved) return EmbedResult::NotFound;
  return limit_is_zero || resolved->contents->empty() ? EmbedResult::Empty : EmbedResult::Found;
}

Token *Preprocessor::has_embed(Token *name, std::span<Token> call) {
  SpanCursor cursor(call, name->location);
  cursor.advance();
  if (!match(cursor, Punct::LParen)) {
    report_error(_ctx, {*name, PPUnaryError::ExpectedLParenAfter, name->text});
    return make_synthetic_int(_ctx.short_arena(), *name, bits::to_underlying(EmbedResult::NotFound));
  }
  const auto prefix = scan_balanced_prefix(cursor.rest(), CommaHandling::Keep);
  const auto result = bits::to_underlying(evaluate_has_embed(*name, cursor.rest().first(prefix.tokens.size())));
  cursor.skip(prefix.tokens.size());
  if (!match(cursor, Punct::RParen))
    report_error(_ctx, {*name, PPUnaryError::ExpectedRParenAfterOperand, name->text});
  return make_synthetic_int(_ctx.short_arena(), *name, result);
}

void DirectiveProcessor::enter_include(const Token &hash, const ResolvedHeader &header) {
  const auto id = add_dependency(hash, header);
  if (_pragma_once.contains(header.path)) return;
  if (_sources.include_depth() >= MAX_INCLUDE_DEPTH) {
    report_error(_ctx, {hash, PPNullaryError::IncludeDepthExceeded});
    return;
  }
  _sources.enter_include(id, header.search_index);
}

} // namespace pepp::tc::c
