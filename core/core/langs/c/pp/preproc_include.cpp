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

#include "core/io/in_memory_filesystem_provider.hpp"
#include "core/langs/c/pp/embed_parameters.hpp"
#include "core/langs/c/pp/header_search.hpp"
#include "core/langs/c/pp/preproc.hpp"
#include "core/langs/c/pp/synthetic_token.hpp"
#include "core/math/bitmanip/enums.hpp"

namespace pepp::tc::c {

support::SourceFileID Preprocessor::load_file(const std::string &normalized) {
  auto &sources = _ctx.sources();
  if (auto id = sources.find(normalized); id && sources.has_contents(id)) return id;
  const auto contents = _ctx.vfs().read_file(normalized);
  if (!contents) return {};
  return sources.find_or_add(normalized, contents);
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
  const auto size = skip_until(cursor.rest(), Punct::RParen);
  SpanCursor operands(cursor.rest().first(size), name->location);
  cursor.skip(size);
  const auto header = _directives.read_header_operand(operands);
  if (!header) report_error(_ctx, {*name, PPUnaryError::ExpectedHeaderName, name->text});
  else if (!operands.at_end() || !match(cursor, Punct::RParen))
    report_error(_ctx, {*name, PPUnaryError::ExpectedRParenAfterOperand, name->text});
  const bool found = header && resolve_operand(*name, *header, is_next);
  return make_synthetic_int(_ctx.short_arena(), *name, found ? 1 : 0);
}

EmbedResult Preprocessor::evaluate_has_embed(const Token &name, std::span<Token> operands) {
  SpanCursor cursor(operands, name.location);
  const auto header = _directives.read_header_operand(cursor);
  if (!header) {
    report_error(_ctx, {name, PPUnaryError::ExpectedHeaderName, name.text});
    return EmbedResult::NotFound;
  }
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
  const auto size = skip_until(cursor.rest(), Punct::RParen);
  const auto result = bits::to_underlying(evaluate_has_embed(*name, cursor.rest().first(size)));
  cursor.skip(size);
  if (!match(cursor, Punct::RParen))
    report_error(_ctx, {*name, PPUnaryError::ExpectedRParenAfterOperand, name->text});
  return make_synthetic_int(_ctx.short_arena(), *name, result);
}

} // namespace pepp::tc::c
