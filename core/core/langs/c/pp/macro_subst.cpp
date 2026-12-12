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

#include "core/langs/c/pp/macro_subst.hpp"
#include <utility>
#include "core/langs/c/pp/error.hpp"
#include "core/langs/c/pp/token_util.hpp"

namespace pepp::tc::c {
namespace {

using lex::TokenCategory;

// Spells tokens as a string literal. Escapes \ and " only in string, character, and invalid tokens (e.g., an unclosed
// literal).
std::string stringize_text(std::span<const Token> tokens) {
  std::string out = "\"";
  for (std::size_t i = 0; i < tokens.size(); ++i) {
    const Token &t = tokens[i];
    if (i != 0 && t.has_space()) out.push_back(' ');
    const bool escape = t.category == TokenCategory::String || t.category == TokenCategory::Char ||
                        t.category == TokenCategory::Invalid;
    for (char c : t.text) {
      if (escape && (c == '\\' || c == '"')) out.push_back('\\');
      out.push_back(c);
    }
  }
  out.push_back('"');
  return out;
}

} // namespace

Substitution::Substitution(CompileContext &ctx, Expander expand) : _ctx(ctx), _expand(std::move(expand)) {}

Token Substitution::stringize(const Token &hash_tok, std::span<const Token> arg) {
  Token tok = lex_single_token(_ctx, stringize_text(arg), _ctx.short_arena()).value();
  tok.location = hash_tok.location;
  tok.display_line = hash_tok.display_line;
  tok.display_file = hash_tok.display_file;
  tok.set_flag(lex::TokenFlag::AtBol, hash_tok.at_bol());
  tok.set_flag(lex::TokenFlag::HasSpace, hash_tok.has_space());
  return tok;
}

Token Substitution::paste_tokens(const Token &lhs, const Token &rhs) {
  std::string combined;
  combined.reserve(lhs.text.size() + rhs.text.size());
  combined.append(lhs.text);
  combined.append(rhs.text);
  auto lexed = lex_single_token(_ctx, combined, _ctx.short_arena());
  if (!lexed || lexed->category == TokenCategory::Invalid) {
    report_error(_ctx, {lhs.location, PPBinaryError::InvalidPaste, lhs.text, rhs.text});
    return lhs;
  }
  Token tok = *lexed;
  tok.location = lhs.location;
  tok.display_line = lhs.display_line;
  tok.display_file = lhs.display_file;
  tok.set_flag(lex::TokenFlag::AtBol, lhs.at_bol());
  tok.set_flag(lex::TokenFlag::HasSpace, lhs.has_space());
  return tok;
}

std::vector<Token> Substitution::run(const Macro &macro, std::span<const Token> body, std::vector<MacroArg> &args) {
  auto find_arg = [&](std::string_view name) -> MacroArg * {
    for (auto &a : args)
      if (a.name == name) return &a;
    return nullptr;
  };
  // Test variadic arguments after expansion, so an argument that expands to nothing counts as empty.
  auto va_is_empty = [&]() -> bool {
    for (auto &a : args) {
      if (!a.is_va_args) continue;
      return expand_arg(a).empty();
    }
    return true;
  };
  // Returns the token at an index, or null past the end of the body.
  auto body_at = [&](std::size_t i) -> const Token * { return i < body.size() ? &body[i] : nullptr; };
  // Returns the unexpanded tokens of a paste operand, which is a parameter, a #parameter, or one token. Advances the
  // index to the operand's last token.
  auto read_operand = [&](std::size_t &i) -> std::vector<Token> {
    const Token *t = &body[i];
    const Token *name = body_at(i + 1);
    if (t->is_punct(Punct::Hash) && name && name->category == TokenCategory::Ident) {
      if (const auto *arg = find_arg(name->text)) {
        ++i;
        return {stringize(*t, arg->tokens)};
      }
    }
    if (t->category == TokenCategory::Ident) {
      if (const auto *arg = find_arg(t->text)) return {arg->tokens.begin(), arg->tokens.end()};
    }
    return {*t};
  };

  std::vector<Token> out;
  // An empty parameter or __VA_OPT__ passes its leading space to the next placed token.
  bool pending_space = false;
  auto place = [&](Token tok) {
    if (pending_space) tok.set_flag(lex::TokenFlag::HasSpace);
    pending_space = false;
    out.push_back(tok);
  };
  // Place the expansion of a parameter or __VA_OPT__, giving its leading space to the first token placed.
  auto place_expansion = [&](std::span<const Token> expanded, const Token *origin) {
    if (expanded.empty()) pending_space |= origin->has_space();
    for (std::size_t e = 0; e < expanded.size(); ++e) {
      Token c = expanded[e];
      if (e == 0) c.set_flag(lex::TokenFlag::HasSpace, origin->has_space());
      place(c);
    }
  };
  for (std::size_t i = 0; i < body.size();) {
    const Token *t = &body[i];
    const Token *next = body_at(i + 1);
    // Expand a C23 __VA_OPT__(...) operand only when __VA_ARGS__ is non-empty.
    if (macro.is_variadic() && t->is_ident("__VA_OPT__") && next && next->is_punct(Punct::LParen)) {
      const std::size_t first = i + 2;
      std::size_t end = first;
      int depth = 1;
      for (; end < body.size(); ++end) {
        if (body[end].is_punct(Punct::LParen)) ++depth;
        else if (body[end].is_punct(Punct::RParen) && --depth == 0) break;
      }
      std::vector<Token> operand;
      if (!va_is_empty()) operand = run(macro, body.subspan(first, end - first), args);
      place_expansion(operand, t);
      i = end < body.size() ? end + 1 : end;
      continue;
    }

    // For , ## __VA_ARGS__ with empty variadic arguments, GNU drops the comma.
    const Token *after_paste = body_at(i + 2);
    if (t->is_punct(Punct::Comma) && next && next->is_punct(Punct::Hash2) && after_paste &&
        after_paste->is_ident(macro.va_args_name)) {
      const auto *va = find_arg(macro.va_args_name);
      if (va && !va->tokens.empty()) {
        place(*t);
        place_expansion(va->tokens, after_paste);
      }
      i += 3;
      continue;
    }

    // Paste lhs ## rhs, including chains (e.g., a ## b ## c) and empty operands.
    std::size_t operand_end = i;
    if (t->is_punct(Punct::Hash) && next && next->category == TokenCategory::Ident && find_arg(next->text))
      operand_end = i + 1;
    if (const Token *after_operand = body_at(operand_end + 1); after_operand && after_operand->is_punct(Punct::Hash2)) {
      // Like a parameter, an operand's first token takes the space before the operand, and an empty operand passes
      // that space on.
      auto take_space = [&](std::vector<Token> &operand, const Token *origin) {
        if (operand.empty()) pending_space |= origin->has_space();
        else operand.front().set_flag(lex::TokenFlag::HasSpace, origin->has_space());
      };
      std::vector<Token> acc = read_operand(i);
      take_space(acc, t);

      while (body_at(i + 1) && body_at(i + 1)->is_punct(Punct::Hash2)) {
        const Token *rhs_tok = body_at(i + 2);
        if (!rhs_tok) {
          ++i;
          break;
        }
        i += 2;
        std::vector<Token> rhs = read_operand(i);

        if (acc.empty()) {
          take_space(rhs, rhs_tok);
          acc = std::move(rhs);
        } else if (!rhs.empty()) {
          acc.back() = paste_tokens(acc.back(), rhs.front());
          acc.insert(acc.end(), rhs.begin() + 1, rhs.end());
        }
      }

      for (const Token &a : acc) place(a);
      ++i;
      continue;
    }

    // Stringize a #parameter.
    if (t->is_punct(Punct::Hash) && next && next->category == TokenCategory::Ident) {
      if (const auto *arg = find_arg(next->text)) {
        place(stringize(*t, arg->tokens));
        i += 2;
        continue;
      }
    }

    // Substitute a parameter with its argument, macro-expanding the argument first.
    if (t->category == TokenCategory::Ident) {
      if (auto *arg = find_arg(t->text)) {
        place_expansion(expand_arg(*arg), t);
        ++i;
        continue;
      }
    }

    place(*t);
    ++i;
  }

  return out;
}

std::span<Token> Substitution::expand_arg(MacroArg &arg) {
  if (!arg.expanded) arg.expanded = _expand(_ctx.short_arena().copy_array(std::span<const Token>(arg.tokens)));
  return *arg.expanded;
}

} // namespace pepp::tc::c
