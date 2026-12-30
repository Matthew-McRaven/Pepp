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
#include <expected>
#include <utility>
#include "core/langs/c/lex/identifier.hpp"
#include "core/langs/c/lex/standard_attribute.hpp"
#include "core/langs/c/pp/preproc.hpp"
#include "core/langs/c/pp/synthetic_token.hpp"
#include "core/langs/c/types/builtin_function.hpp"
#include "core/macros.hpp"

namespace pepp::tc::c {
namespace {

Token *eval_simple_builtin(CompileContext &ctx, BuiltinMacro builtin, const Token &call, std::string_view base_file,
                           u32 include_depth) {
  auto &arena = ctx.short_arena();
  switch (builtin) {
  case BuiltinMacro::File: {
    const auto id = ctx.locations().presumed_file(call);
    return make_synthetic_string(arena, call, id ? ctx.sources().name(id) : "<stdin>");
  }
  // Report the line of the macro name for an invocation spanning several lines (C23 6.10.5p3).
  case BuiltinMacro::Line: return make_synthetic_int(arena, call, ctx.locations().presumed_line(call));
  case BuiltinMacro::Counter: return make_synthetic_int(arena, call, ctx.next_counter());
  case BuiltinMacro::BaseFile: return make_synthetic_string(arena, call, base_file);
  case BuiltinMacro::IncludeLevel: return make_synthetic_int(arena, call, include_depth);
  // Treat the date of translation as not available (C23 6.10.9.1p1), so that output is reproducible.
  case BuiltinMacro::Date: return make_synthetic_string(arena, call, "Jan  1 1970");
  case BuiltinMacro::Time: return make_synthetic_string(arena, call, "00:00:00");
  default: PEPP_UNREACHABLE();
  }
}

// Copy the name and any parenthesized operand. Leave EOF pending if the operand is unterminated.
std::vector<Token> collect_operand(SourceStack &sources, const Token &name) {
  std::vector<Token> list{name};
  if (sources.peek()->is_punct(Punct::LParen)) {
    int depth = 0;
    do {
      const auto input = sources.read();
      const Token *t = input.tok;
      if (t->is_eof()) {
        sources.put_back(input);
        break;
      }
      list.push_back(*t);
      if (t->is_punct(Punct::LParen)) ++depth;
      else if (t->is_punct(Punct::RParen)) --depth;
    } while (depth > 0);
  }
  return list;
}

bool has_builtin(const Token &name, const CompileContext &ctx) {
  const auto keyword = keyword_at(name, ctx);
  return (keyword && is_variadic_builtin(*keyword)) || keyword == Keyword::Offsetof || find_builtin_function(name.text);
}

// The operand of __has_attribute, __has_c_attribute or __has_builtin.
struct AttributeName {
  // The attribute prefix (e.g., gnu in gnu::noinline), or null if absent.
  const Token *prefix;
  const Token *name;
};

// Returns the name in a parenthesized operand, or why the operand is malformed (C23 6.10.1p1).
std::expected<AttributeName, PPError> read_attribute_name(const Token &macro, std::span<const Token> operand) {
  ConstSpanCursor cursor(operand, macro.location);
  if (!match(cursor, Punct::LParen))
    return std::unexpected(PPError(macro, PPUnaryError::ExpectedLParenAfter, macro.text));
  const Token *prefix = nullptr, *name = match(cursor, lex::TokenCategory::Identifier);
  if (name && match(cursor, Punct::Colon2)) prefix = std::exchange(name, match(cursor, lex::TokenCategory::Identifier));
  if (!name) return std::unexpected(PPError(macro, PPUnaryError::ExpectedIdentifier, macro.text));
  else if (!match(cursor, Punct::RParen))
    return std::unexpected(PPError(macro, PPUnaryError::ExpectedRParenAfterOperand, macro.text));
  return AttributeName{prefix, name};
}

// Returns false for a GNU attribute accepted by the parser without an effect (e.g., unused).
bool has_gnu_attribute(const Token &name) {
  constexpr std::string_view attributes[] = {name_of(StandardAttribute::Deprecated),
                                             name_of(StandardAttribute::Fallthrough),
                                             name_of(StandardAttribute::Noreturn), "noinline", "warn_unused_result"};
  return std::ranges::contains(attributes, strip_underscores(name.text));
}

u32 has_c_attribute(const AttributeName &attribute_name) {
  if (attribute_name.prefix)
    return strip_underscores(attribute_name.prefix->text) == "gnu" && has_gnu_attribute(*attribute_name.name);
  const auto attribute = find_standard_attribute(attribute_name.name->text);
  return attribute ? standard_attributes[static_cast<std::size_t>(*attribute)].date : 0;
}

} // namespace

u32 Preprocessor::evaluate_feature_test(BuiltinMacro builtin, const Token &macro) {
  const auto call = collect_operand(_sources, macro);
  // Expand macros in the operand (C23 6.10.1p13).
  const auto operand = read_attribute_name(macro, expand_tokens(std::span(call).subspan(1)));
  if (!operand) {
    report_error(_ctx, operand.error());
    return 0;
  }
  switch (builtin) {
  case BuiltinMacro::HasBuiltin: return !operand->prefix && has_builtin(*operand->name, _ctx);
  case BuiltinMacro::HasAttribute: return !operand->prefix && has_gnu_attribute(*operand->name);
  case BuiltinMacro::HasStdAttribute: return has_c_attribute(*operand);
  default: PEPP_UNREACHABLE();
  }
}

Token *Preprocessor::expand_builtin(BuiltinMacro builtin, Token *tok) {
  switch (builtin) {
  // Evaluate __has_include outside #if too, although C23 6.10.1p11 forbids it.
  case BuiltinMacro::HasInclude:
  case BuiltinMacro::HasIncludeNext: {
    auto call = collect_operand(_sources, *tok);
    return has_include(tok, call, builtin == BuiltinMacro::HasIncludeNext);
  }
  case BuiltinMacro::HasEmbed: {
    auto call = collect_operand(_sources, *tok);
    return has_embed(tok, call);
  }
  case BuiltinMacro::HasBuiltin:
  case BuiltinMacro::HasAttribute:
  case BuiltinMacro::HasStdAttribute:
    return make_synthetic_int(_ctx.short_arena(), *tok, evaluate_feature_test(builtin, *tok));
  default: return eval_simple_builtin(_ctx, builtin, *tok, _sources.base_file(), _sources.include_depth());
  }
}

} // namespace pepp::tc::c
