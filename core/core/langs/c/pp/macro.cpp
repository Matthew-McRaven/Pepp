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

#include "core/langs/c/pp/macro.hpp"
#include <algorithm>
#include <utility>
#include "core/langs/c/pp/error.hpp"
#include "core/langs/c/pp/token_util.hpp"

namespace pepp::tc::c {
namespace {

using lex::TokenCategory;

// Returns the location of a token, or the given location past the end of the line.
support::SourceLocation location_at(std::span<const Token> line, std::size_t i, support::SourceLocation end) {
  return i < line.size() ? line[i].location : end;
}

// Report an error and return false if a macro's replacement list is malformed.
bool check_macro_body(CompileContext &ctx, const Macro &macro) {
  for (std::size_t i = 0; i < macro.body.size(); ++i) {
    const Token *t = &macro.body[i];
    if (!macro.is_objlike && t->is_punct(Punct::Hash)) {
      const Token *operand = i + 1 < macro.body.size() ? &macro.body[i + 1] : nullptr;
      const bool is_param =
          operand && operand->category == TokenCategory::Ident &&
          (std::ranges::find(macro.params, operand->text) != macro.params.end() ||
           operand->text == macro.va_args_name || (macro.is_variadic() && operand->text == "__VA_OPT__"));
      if (!is_param) {
        report_error(ctx, {t->location, PPNullaryError::HashWithoutParameter});
        return false;
      }
    }
  }
  if (!macro.body.empty() && (macro.body.front().is_punct(Punct::Hash2) || macro.body.back().is_punct(Punct::Hash2))) {
    const Token &at = macro.body.front().is_punct(Punct::Hash2) ? macro.body.front() : macro.body.back();
    report_error(ctx, {at.location, PPNullaryError::PasteAtEdge});
    return false;
  }
  return true;
}

} // namespace

std::shared_ptr<Macro> MacroTable::find(std::string_view name) const {
  const auto it = _macros.find(name);
  return it == _macros.end() ? nullptr : it->second;
}

void MacroTable::add(std::string name, Macro macro) {
  _macros[std::move(name)] = std::make_shared<Macro>(std::move(macro));
}

void MacroTable::remove(std::string_view name) {
  if (const auto it = _macros.find(name); it != _macros.end()) _macros.erase(it);
}

void read_macro_definition(CompileContext &ctx, MacroTable &macros, std::span<const Token> line,
                           support::SourceLocation end) {
  if (token_at(line, 0).category != TokenCategory::Ident) {
    report_error(ctx, {location_at(line, 0, end), PPNullaryError::ExpectedMacroName});
    return;
  }

  Macro m;
  std::string name(line[0].text);
  std::size_t i = 1;

  // Function-like macros require '(' immediately following the name with no intervening whitespace.
  if (const Token &paren = token_at(line, i); !paren.has_space() && paren.is_punct(Punct::LParen)) {
    m.is_objlike = false;
    ++i;
    while (i < line.size() && !line[i].is_punct(Punct::RParen)) {
      if (!m.params.empty()) {
        if (!line[i].is_punct(Punct::Comma)) {
          report_error(ctx, {line[i].location, PPNullaryError::ExpectedParameterComma});
          break;
        }
        ++i;
      }
      if (token_at(line, i).is_punct(Punct::Dot3)) {
        m.va_args_name = "__VA_ARGS__";
        ++i;
        break;
      }
      if (token_at(line, i).category != TokenCategory::Ident) {
        report_error(ctx, {location_at(line, i, end), PPNullaryError::ExpectedParameterName});
        break;
      }
      std::string param(line[i].text);
      if (std::ranges::find(m.params, param) != m.params.end()) {
        report_error(ctx, {line[i].location, PPUnaryError::DuplicateParameter, param});
        return;
      }
      ++i;
      if (token_at(line, i).is_punct(Punct::Dot3)) {
        m.va_args_name = std::move(param);
        ++i;
        break;
      }
      m.params.push_back(std::move(param));
    }
    if (token_at(line, i).is_punct(Punct::RParen)) ++i;
    else report_error(ctx, {location_at(line, i, end), PPNullaryError::UnterminatedParameterList});
  }

  m.body = ctx.long_arena().copy_array(line.subspan(std::min(i, line.size())));
  if (check_macro_body(ctx, m)) macros.add(std::move(name), std::move(m));
}

} // namespace pepp::tc::c
