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
#include "core/langs/c/pp/predicates.hpp"
#include "core/langs/c/pp/token_util.hpp"
#include "fmt/format.h"

namespace pepp::tc::c {
namespace {

using lex::TokenCategory;

// Spells a token list as a string literal. Escapes \ and " only in string, character, and invalid tokens (e.g., an
// unclosed literal).
std::string stringize_text(const Token *tok) {
  std::string out = "\"";
  for (const Token *t = tok; t && t->category != TokenCategory::Eof; t = t->next) {
    if (t != tok && t->has_space()) out.push_back(' ');
    const bool escape = t->category == TokenCategory::String || t->category == TokenCategory::Char ||
                        t->category == TokenCategory::Invalid;
    for (char c : t->text) {
      if (escape && (c == '\\' || c == '"')) out.push_back('\\');
      out.push_back(c);
    }
  }
  out.push_back('"');
  return out;
}

} // namespace

Substitution::Substitution(CompileContext &ctx, Lexer &lexer, Expander expand)
    : _ctx(ctx), _lexer(lexer), _expand(std::move(expand)) {}

Token *Substitution::stringize(const Token *hash_tok, const Token *arg) {
  Token *tok = _lexer.tokenize(stringize_text(arg), _ctx.short_arena()).head;
  tok->next = nullptr;
  tok->location = hash_tok->location;
  tok->display_line = hash_tok->display_line;
  tok->display_file = hash_tok->display_file;
  tok->set_flag(lex::TokenFlag::AtBol, hash_tok->at_bol());
  tok->set_flag(lex::TokenFlag::HasSpace, hash_tok->has_space());
  return tok;
}

Token *Substitution::paste_tokens(const Token *lhs, const Token *rhs) {
  std::string combined;
  combined.reserve(lhs->text.size() + rhs->text.size());
  combined.append(lhs->text);
  combined.append(rhs->text);
  auto list = _lexer.tokenize(combined, _ctx.short_arena());
  Token *tok = list.head;
  if (!tok || tok->category == TokenCategory::Eof || tok->category == TokenCategory::Invalid ||
      (tok->next && tok->next->category != TokenCategory::Eof)) {
    _ctx.report(lhs->location, Severity::Error,
                fmt::format("pasting '{}' and '{}' does not produce a valid token", lhs->text, rhs->text));
    return clone_token(_ctx.short_arena(), lhs);
  }
  tok->next = nullptr;
  tok->location = lhs->location;
  tok->display_line = lhs->display_line;
  tok->display_file = lhs->display_file;
  tok->set_flag(lex::TokenFlag::AtBol, lhs->at_bol());
  tok->set_flag(lex::TokenFlag::HasSpace, lhs->has_space());
  return tok;
}

Token *Substitution::run(const Macro &macro, const Token *body, std::vector<MacroArg> &args,
                         const Token *call_site) {
  auto find_arg = [&](std::string_view name) -> MacroArg * {
    for (auto &a : args)
      if (a.name == name) return &a;
    return nullptr;
  };
  // Test variadic arguments after expansion, so an argument that expands to nothing counts as empty.
  auto va_is_empty = [&]() -> bool {
    for (auto &a : args) {
      if (!a.is_va_args) continue;
      const Token *expanded = expand_arg(a);
      return !expanded || expanded->category == TokenCategory::Eof;
    }
    return true;
  };
  // Returns the unexpanded tokens of a paste operand, which is a parameter, a #parameter, or one token. Advances the
  // cursor to the operand's last token.
  auto read_operand = [&](const Token *&t) -> Token * {
    if (t->is_punct(Punct::Hash) && t->next && t->next->category == TokenCategory::Ident) {
      if (const auto *arg = find_arg(t->next->text)) {
        const Token *hash = t;
        t = t->next;
        return stringize(hash, arg->tokens);
      }
    }
    if (t->category == TokenCategory::Ident) {
      if (const auto *arg = find_arg(t->text)) return clone_list(_ctx.short_arena(), arg->tokens);
    }
    return clone_token(_ctx.short_arena(), t);
  };

  TokenList out;
  // An empty parameter or __VA_OPT__ passes its leading space to the next placed token.
  bool pending_space = false;
  auto place = [&](Token *tok) {
    if (pending_space) tok->set_flag(lex::TokenFlag::HasSpace);
    pending_space = false;
    out.push_back(tok);
  };
  // Place the expansion of a parameter or __VA_OPT__, giving its leading space to the first token placed.
  auto place_expansion = [&](Token *expanded, const Token *origin) {
    if (!expanded || expanded->category == TokenCategory::Eof) pending_space |= origin->has_space();
    for (Token *e = expanded; e && e->category != TokenCategory::Eof; e = e->next) {
      Token *c = clone_token(_ctx.short_arena(), e);
      if (e == expanded) c->set_flag(lex::TokenFlag::HasSpace, origin->has_space());
      place(c);
    }
  };
  for (const Token *t = body; t && t->category != TokenCategory::Eof;) {
    // Expand a C23 __VA_OPT__(...) operand only when __VA_ARGS__ is non-empty.
    if (macro.is_variadic() && is_ident(t, "__VA_OPT__") && t->next && t->next->is_punct(Punct::LParen)) {
      const Token *inner = t->next->next;
      TokenList va_opt;
      int depth = 1;
      while (inner && inner->category != TokenCategory::Eof && depth > 0) {
        if (inner->is_punct(Punct::LParen)) ++depth;
        else if (inner->is_punct(Punct::RParen) && --depth == 0) break;
        va_opt.push_back(clone_token(_ctx.short_arena(), inner));
        inner = inner->next;
      }
      va_opt.end_with(new_eof(_ctx.short_arena(), t));
      place_expansion(va_is_empty() ? nullptr : run(macro, va_opt.head, args, call_site), t);
      t = (inner && inner->is_punct(Punct::RParen)) ? inner->next : inner;
      continue;
    }

    // For , ## __VA_ARGS__ with empty variadic arguments, GNU drops the comma.
    if (t->is_punct(Punct::Comma) && t->next && t->next->is_punct(Punct::Hash2) && t->next->next &&
        is_ident(t->next->next, macro.va_args_name)) {
      const auto *va = find_arg(macro.va_args_name);
      if (va && va->tokens && va->tokens->category != TokenCategory::Eof) {
        place(clone_token(_ctx.short_arena(), t));
        place_expansion(va->tokens, t->next->next);
      }
      t = t->next->next->next;
      continue;
    }

    // Paste lhs ## rhs, including chains (e.g., a ## b ## c) and empty operands.
    const Token *operand_end = t;
    if (t->is_punct(Punct::Hash) && t->next && t->next->category == TokenCategory::Ident && find_arg(t->next->text))
      operand_end = t->next;
    if (operand_end->next && operand_end->next->is_punct(Punct::Hash2)) {
      // Like a parameter, an operand's first token takes the space before the operand, and an empty operand passes
      // that space on.
      auto take_space = [&](Token *operand, const Token *origin) {
        if (!operand || operand->category == TokenCategory::Eof) pending_space |= origin->has_space();
        else operand->set_flag(lex::TokenFlag::HasSpace, origin->has_space());
      };
      const Token *operand_start = t;
      Token *acc = read_operand(t);
      take_space(acc, operand_start);

      while (t->next && t->next->is_punct(Punct::Hash2)) {
        const Token *rhs_tok = t->next->next;
        if (!rhs_tok || rhs_tok->category == TokenCategory::Eof) {
          t = t->next;
          break;
        }
        t = rhs_tok;
        Token *rhs_list = read_operand(t);

        const bool acc_empty = !acc || acc->category == TokenCategory::Eof;
        const bool rhs_empty = !rhs_list || rhs_list->category == TokenCategory::Eof;

        if (acc_empty) {
          take_space(rhs_list, rhs_tok);
          acc = rhs_list;
        } else if (!acc_empty && !rhs_empty) {
          Token *prev_lhs = nullptr;
          Token *last_lhs = acc;
          while (last_lhs->next && last_lhs->next->category != TokenCategory::Eof) {
            prev_lhs = last_lhs;
            last_lhs = last_lhs->next;
          }
          Token *pasted = paste_tokens(last_lhs, rhs_list);
          pasted->next = rhs_list->next;
          if (prev_lhs) prev_lhs->next = pasted;
          else acc = pasted;
        }
      }

      for (Token *a = acc; a && a->category != TokenCategory::Eof; a = a->next)
        place(clone_token(_ctx.short_arena(), a));
      t = t->next;
      continue;
    }

    // Stringize a #parameter.
    if (t->is_punct(Punct::Hash) && t->next && t->next->category == TokenCategory::Ident) {
      if (const auto *arg = find_arg(t->next->text)) {
        place(stringize(t, arg->tokens));
        t = t->next->next;
        continue;
      }
    }

    // Substitute a parameter with its argument, macro-expanding the argument first.
    if (t->category == TokenCategory::Ident) {
      if (auto *arg = find_arg(t->text)) {
        place_expansion(expand_arg(*arg), t);
        t = t->next;
        continue;
      }
    }

    place(clone_token(_ctx.short_arena(), t));
    t = t->next;
  }

  return out.end_with(new_eof(_ctx.short_arena(), call_site));
}

Token *Substitution::expand_arg(MacroArg &arg) {
  if (!arg.expanded) arg.expanded = _expand(clone_list(_ctx.short_arena(), arg.tokens));
  return arg.expanded;
}

} // namespace pepp::tc::c
