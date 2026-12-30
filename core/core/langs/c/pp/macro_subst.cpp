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
#include <algorithm>
#include <utility>
#include "core/langs/c/lex/escape.hpp"
#include "core/langs/c/pp/error.hpp"
#include "core/langs/c/pp/synthetic_token.hpp"

namespace pepp::tc::c {
namespace {

using lex::TokenCategory;

// Returns true for a string literal or character constant, even an unclosed or malformed one.
bool is_literal(const Token &tok) noexcept {
  if (tok.category == TokenCategory::Invalid)
    return tok.lex_error() != LexError::StrayCharacter && tok.lex_error() != LexError::InvalidIdentifier;
  else return tok.category == TokenCategory::StringLiteral || tok.category == TokenCategory::CharacterConstant;
}

// A token without text is a placemarker, which stands for an empty operand (C23 6.10.4.3p2).
bool is_placemarker(const Token &tok) noexcept { return tok.text.empty(); }

// Pass the white space before each placemarker to the next token.
SubstitutedList remove_placemarkers(std::span<const Token> tokens) {
  std::vector<Token> kept;
  bool pending_space = false;
  for (Token tok : tokens) {
    if (pending_space) tok.set_flag(lex::TokenFlag::HasSpace);
    pending_space = is_placemarker(tok) && tok.has_space();
    if (!is_placemarker(tok)) kept.push_back(tok);
  }
  return {std::move(kept), pending_space};
}

// Join tokens into a string literal, escaping \ and " only within string literals and character constants
// (C23 6.10.4.2p2).
std::string stringize_text(std::span<const Token> tokens) {
  std::string out = "\"";
  for (std::size_t i = 0; i < tokens.size(); ++i) {
    const Token &t = tokens[i];
    if (i != 0 && t.has_space()) out.push_back(' ');
    if (is_literal(t)) append_escaped(out, t.text);
    else out += t.text;
  }
  out.push_back('"');
  return out;
}

} // namespace

Substitution::Substitution(CompileContext &ctx, Expander expand) : _ctx(ctx), _expand(std::move(expand)) {}

Token Substitution::stringize(const Token &hash_tok, std::span<const Token> arg, ExpansionID expansion) {
  Token tok = lex_single_token(_ctx, stringize_text(arg), _ctx.short_arena()).value();
  set_replacement_site(tok, hash_tok, expansion);
  return tok;
}

Token Substitution::paste_tokens(const Token &lhs, const Token &rhs, ExpansionID expansion) {
  if (is_placemarker(rhs)) return lhs;
  else if (is_placemarker(lhs)) {
    Token tok = rhs;
    tok.set_flag(lex::TokenFlag::HasSpace, lhs.has_space());
    return tok;
  }
  std::string combined;
  combined.reserve(lhs.text.size() + rhs.text.size());
  combined.append(lhs.text);
  combined.append(rhs.text);
  auto lexed = lex_single_token(_ctx, combined, _ctx.short_arena());
  if (!lexed || lexed->category == TokenCategory::Invalid) {
    // Report an invalid paste as GCC does, although C23 6.10.4.3p3 requires no diagnostic.
    report_error(_ctx, {lhs, PPBinaryError::InvalidPaste, lhs.text, rhs.text});
    Token fallback = lhs;
    fallback.set_flag(TokenFlag::Diagnosed);
    return fallback;
  }
  set_replacement_site(*lexed, lhs, expansion);
  return *lexed;
}

Token Substitution::with_expansion(Token tok, ExpansionID expansion) {
  tok.expansion = expansion;
  return tok;
}

void Substitution::append_argument(std::span<const Token> tokens, const Token &parameter, ExpansionID expansion,
                                   std::vector<Token> &out) {
  struct ArgumentEntry {
    ExpansionID prior_expansion;
    ExpansionID entry;
  };
  std::vector<ArgumentEntry> entries;
  for (Token tok : tokens) {
    auto it = std::ranges::find(entries, tok.expansion, &ArgumentEntry::prior_expansion);
    if (it == entries.end()) {
      const auto entry = _ctx.locations().add_expansion(ArgumentExpansion{.parameter_site = parameter.location,
                                                                         .parent = expansion,
                                                                         .parameter = parameter.ident_id(),
                                                                         .prior_expansion = tok.expansion});
      entries.push_back({tok.expansion, entry});
      it = entries.end() - 1;
    }
    out.push_back(with_expansion(tok, it->entry));
  }
}

namespace {

// Returns the argument bound to the parameter with an identifier ID, or null if there is none.
MacroArg *find_arg(std::span<MacroArg> args, IdentID id) {
  for (auto &arg : args)
    if (arg.ident_id == id) return &arg;
  return nullptr;
}

} // namespace

SubstitutedList Substitution::run(const Macro &macro, std::span<const Token> body, std::span<MacroArg> args,
                                  ExpansionID expansion) {
  std::vector<Token> out;
  substitute({macro, body, args, expansion}, out);
  return remove_placemarkers(out);
}

// Apply each # before the ## that takes its result, and each ## from left to right (C23 6.10.4.2p2, 6.10.4.3p3).
void Substitution::substitute(const Replacement &r, std::vector<Token> &out) {
  for (std::size_t i = 0; i < r.body.size();) {
    if (const auto resume = substitute_gnu_comma(r, i, out)) {
      i = *resume;
      continue;
    }
    i = append_operand(r, i, out);
    while (token_at(r.body, i).is_punct(Punct::Hash2)) {
      const auto rhs = out.size();
      i = append_operand(r, i + 1, out);
      out[rhs - 1] = paste_tokens(out[rhs - 1], out[rhs], r.expansion);
      out.erase(out.begin() + rhs);
    }
  }
}

// Returns true if the variadic arguments are empty. Expands them first, so an argument that expands to nothing counts.
bool Substitution::va_is_empty(std::span<MacroArg> args) {
  for (auto &arg : args)
    if (arg.is_va_args) return prescan_argument(arg).empty();
  return true;
}

// As in GNU C, drop the comma of , ## __VA_ARGS__ if the invocation omits the variable arguments.
std::optional<std::size_t> Substitution::substitute_gnu_comma(const Replacement &r, std::size_t i,
                                                              std::vector<Token> &out) {
  const Token &va_name = token_at(r.body, i + 2);
  if (!r.macro.is_variadic() || !r.body[i].is_punct(Punct::Comma) || !token_at(r.body, i + 1).is_punct(Punct::Hash2) ||
      !va_name.is_ident(r.macro.va_args_id))
    return std::nullopt;
  const auto *va = find_arg(r.args, r.macro.va_args_id);
  if (!va) return i + 3;
  // Pasting a placemarker (i.e., an empty argument) leaves the comma unchanged (C23 6.10.4.3p3).
  if (!va->is_omitted) out.push_back(with_expansion(r.body[i], r.expansion));
  append_argument(va->unexpanded, va_name, r.expansion, out);
  return i + 3;
}

std::size_t Substitution::append_operand(const Replacement &r, std::size_t i, std::vector<Token> &out) {
  const Token &tok = r.body[i];
  const auto start = out.size();
  std::size_t end = i + 1;
  MacroArg *arg = tok.category == TokenCategory::Identifier ? find_arg(r.args, tok.ident_id()) : nullptr;
  if (r.macro.function_like && tok.is_punct(Punct::Hash)) {
    std::vector<Token> substituted;
    end = append_operand(r, i + 1, substituted);
    out.push_back(stringize(tok, remove_placemarkers(substituted).tokens, r.expansion));
  } else if (r.macro.is_variadic() && tok.is_ident(PPIdent::VaOpt)) {
    auto replacement = r;
    replacement.body = va_opt_operand(r.body, i).value();
    end = i + va_opt_length(replacement.body);
    if (!va_is_empty(r.args)) substitute(replacement, out);
  } else if (arg) {
    // Expand macros in the argument unless the parameter is an operand of # or ## (C23 6.10.4.1p4).
    const Token &previous = i > 0 ? r.body[i - 1] : eof_token();
    const bool is_hash_operand = previous.is_punct(Punct::Hash) || previous.is_punct(Punct::Hash2) ||
                                 token_at(r.body, end).is_punct(Punct::Hash2);
    append_argument(is_hash_operand ? arg->unexpanded : prescan_argument(*arg), tok, r.expansion, out);
  } else out.push_back(with_expansion(tok, r.expansion));
  if (out.size() == start) out.emplace_back();
  out[start].set_flag(lex::TokenFlag::HasSpace, tok.has_space());
  return end;
}

std::span<Token> Substitution::prescan_argument(MacroArg &arg) {
  if (!arg.expanded) arg.expanded = _expand(arg.unexpanded);
  return *arg.expanded;
}

} // namespace pepp::tc::c
