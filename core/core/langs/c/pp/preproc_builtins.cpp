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

// Returns false for a GNU attribute accepted by the parser without an effect (e.g., unused).
bool has_gnu_attribute(const Token &name) {
  constexpr std::string_view attributes[] = {name_of(StandardAttribute::Deprecated),
                                             name_of(StandardAttribute::Fallthrough),
                                             name_of(StandardAttribute::Noreturn), "noinline", "warn_unused_result"};
  return std::ranges::contains(attributes, strip_underscores(name.text));
}

// Returns the value of a __has_c_attribute expression, given its operand in parentheses.
u32 has_c_attribute(std::span<const Token> operand) {
  // A 'gnu' '::' <identifier> operand makes five tokens, with 'gnu' at index 1.
  if (operand.size() == 5 && strip_underscores(operand[1].text) == "gnu" && operand[2].is_punct(Punct::Colon2))
    return has_gnu_attribute(operand[3]);
  const auto attribute = operand.size() == 3 ? find_standard_attribute(operand[1].text) : std::nullopt;
  return attribute ? standard_attributes[static_cast<std::size_t>(*attribute)].date : 0;
}

} // namespace

std::span<Token> Preprocessor::expand_operand(const Token &name) {
  const auto call = collect_operand(_sources, name);
  return expand_tokens(std::span(call).subspan(1));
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
  case BuiltinMacro::HasBuiltin: {
    const auto operand = expand_operand(*tok);
    // A one-token operand makes three tokens, with the operand at index 1.
    return make_synthetic_int(_ctx.short_arena(), *tok, operand.size() == 3 && has_builtin(operand[1], _ctx));
  }
  case BuiltinMacro::HasAttribute: {
    const auto operand = expand_operand(*tok);
    return make_synthetic_int(_ctx.short_arena(), *tok, operand.size() == 3 && has_gnu_attribute(operand[1]));
  }
  case BuiltinMacro::HasStdAttribute:
    return make_synthetic_int(_ctx.short_arena(), *tok, has_c_attribute(expand_operand(*tok)));
  default: return eval_simple_builtin(_ctx, builtin, *tok, _sources.base_file(), _sources.include_depth());
  }
}

} // namespace pepp::tc::c
