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

std::vector<Token> Substitution::substitute_argument_tokens(std::span<const Token> tokens, const Token &parameter,
                                                            ExpansionID expansion) {
  struct ArgumentEntry {
    ExpansionID prior_expansion;
    ExpansionID entry;
  };
  std::vector<ArgumentEntry> entries;
  std::vector<Token> out(tokens.begin(), tokens.end());
  for (Token &tok : out) {
    auto it = std::ranges::find(entries, tok.expansion, &ArgumentEntry::prior_expansion);
    if (it == entries.end()) {
      const auto entry = _ctx.locations().add_expansion(ArgumentExpansion{.parameter_site = parameter.location,
                                                                         .parent = expansion,
                                                                         .parameter = parameter.ident_id(),
                                                                         .prior_expansion = tok.expansion});
      entries.push_back({tok.expansion, entry});
      it = entries.end() - 1;
    }
    tok.expansion = it->entry;
  }
  return out;
}

// A replacement list whose empty substitutions pass their white space to the next token.
class Substitution::ReplacementBuilder {
public:
  void append(Token tok) {
    if (_pending_space) tok.set_flag(lex::TokenFlag::HasSpace);
    _pending_space = false;
    _out.push_back(tok);
  }
  void append_expansion(std::span<const Token> expanded, const Token &replaced) {
    if (expanded.empty()) _pending_space |= replaced.has_space();
    for (std::size_t i = 0; i < expanded.size(); ++i) {
      Token tok = expanded[i];
      if (i == 0) tok.set_flag(lex::TokenFlag::HasSpace, replaced.has_space());
      append(tok);
    }
  }
  void apply_leading_space(std::vector<Token> &operand, const Token &replaced) {
    if (operand.empty()) _pending_space |= replaced.has_space();
    else operand.front().set_flag(lex::TokenFlag::HasSpace, replaced.has_space());
  }
  void append_va_opt(SubstitutedList operand, const Token &replaced) {
    append_expansion(operand.tokens, replaced);
    _pending_space |= operand.has_trailing_space;
  }
  SubstitutedList finish() { return {std::move(_out), _pending_space}; }

private:
  std::vector<Token> _out;
  bool _pending_space = false;
};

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
  return substitute({macro, body, args, expansion});
}

SubstitutedList Substitution::substitute(const Replacement &r) {
  ReplacementBuilder builder;
  for (std::size_t i = 0; i < r.body.size();) i = substitute_at(r, i, builder);
  return builder.finish();
}

std::size_t Substitution::substitute_at(const Replacement &r, std::size_t i, ReplacementBuilder &builder) {
  if (const auto resume = substitute_va_opt(r, i, builder)) return *resume;
  if (const auto resume = substitute_gnu_comma(r, i, builder)) return *resume;
  if (const auto resume = substitute_paste_chain(r, i, builder)) return *resume;
  if (const auto resume = substitute_stringized(r, i, builder)) return *resume;
  if (const auto resume = substitute_argument(r, i, builder)) return *resume;
  builder.append(with_expansion(r.body[i], r.expansion));
  return i + 1;
}

// Returns true if the variadic arguments are empty. Expands them first, so an argument that expands to nothing counts.
bool Substitution::va_is_empty(std::span<MacroArg> args) {
  for (auto &arg : args)
    if (arg.is_va_args) return prescan_argument(arg).empty();
  return true;
}

// Expand a C23 __VA_OPT__(...) operand only when __VA_ARGS__ is non-empty.
std::optional<std::size_t> Substitution::substitute_va_opt(const Replacement &r, std::size_t i,
                                                           ReplacementBuilder &builder) {
  if (!r.macro.is_variadic() || !r.body[i].is_ident(PPIdent::VaOpt) ||
      !token_at(r.body, i + 1).is_punct(Punct::LParen))
    return std::nullopt;
  const std::size_t first = i + 2;
  const auto operand = r.body.subspan(first, skip_until(r.body.subspan(first), Punct::RParen));
  SubstitutedList expanded;
  if (!va_is_empty(r.args)) {
    auto replacement = r;
    replacement.body = operand;
    expanded = substitute(replacement);
  }
  builder.append_va_opt(std::move(expanded), r.body[i]);
  return std::min(first + operand.size() + 1, r.body.size());
}

// As in GNU C, drop the comma of , ## __VA_ARGS__ if the invocation omits the variable arguments.
std::optional<std::size_t> Substitution::substitute_gnu_comma(const Replacement &r, std::size_t i,
                                                              ReplacementBuilder &builder) {
  const Token &va_name = token_at(r.body, i + 2);
  if (!r.macro.is_variadic() || !r.body[i].is_punct(Punct::Comma) || !token_at(r.body, i + 1).is_punct(Punct::Hash2) ||
      !va_name.is_ident(r.macro.va_args_id))
    return std::nullopt;
  const auto *va = find_arg(r.args, r.macro.va_args_id);
  if (!va) return i + 3;
  // Pasting a placemarker (i.e., an empty argument) leaves the comma unchanged (C23 6.10.4.3p3).
  if (!va->is_omitted) builder.append(with_expansion(r.body[i], r.expansion));
  for (const Token &tok : substitute_argument_tokens(va->unexpanded, va_name, r.expansion)) builder.append(tok);
  return i + 3;
}

// Returns the unexpanded tokens of a paste operand (i.e., a parameter, a #parameter, or one token) and where it ends.
Substitution::Operand Substitution::read_operand(const Replacement &r, std::size_t i) {
  const Token &t = r.body[i];
  const Token &name = token_at(r.body, i + 1);
  if (t.is_punct(Punct::Hash) && name.category == TokenCategory::Identifier) {
    if (const auto *arg = find_arg(r.args, name.ident_id()))
      return {{stringize(t, arg->unexpanded, r.expansion)}, i + 1};
  }
  if (t.category == TokenCategory::Identifier) {
    if (const auto *arg = find_arg(r.args, t.ident_id()))
      return {substitute_argument_tokens(arg->unexpanded, t, r.expansion), i};
  }
  return {{with_expansion(t, r.expansion)}, i};
}

std::vector<Token> Substitution::paste_operands(std::vector<Token> lhs, std::vector<Token> rhs, ExpansionID expansion) {
  if (lhs.empty()) {
    // A paste takes its leading space from the first operand, even an empty one.
    if (!rhs.empty()) rhs.front().set_flag(lex::TokenFlag::HasSpace, false);
    return rhs;
  }
  if (!rhs.empty()) {
    lhs.back() = paste_tokens(lhs.back(), rhs.front(), expansion);
    lhs.insert(lhs.end(), rhs.begin() + 1, rhs.end());
  }
  return lhs;
}

// Paste lhs ## rhs, including chains (e.g., a ## b ## c) and empty operands. Evaluates each # just before the ## using
// it, and each ## from left to right (C23 6.10.4.2p2, 6.10.4.3p3).
std::optional<std::size_t> Substitution::substitute_paste_chain(const Replacement &r, std::size_t i,
                                                                ReplacementBuilder &builder) {
  const Token &t = r.body[i];
  const Token &next = token_at(r.body, i + 1);
  std::size_t operand_end = i;
  if (t.is_punct(Punct::Hash) && next.category == TokenCategory::Identifier && find_arg(r.args, next.ident_id()))
    operand_end = i + 1;
  if (!token_at(r.body, operand_end + 1).is_punct(Punct::Hash2)) return std::nullopt;

  Operand first = read_operand(r, i);
  builder.apply_leading_space(first.tokens, t);
  std::vector<Token> acc = std::move(first.tokens);
  std::size_t last = first.last;
  while (token_at(r.body, last + 1).is_punct(Punct::Hash2)) {
    const std::size_t rhs_index = last + 2;
    if (rhs_index >= r.body.size()) {
      ++last;
      break;
    }
    Operand rhs = read_operand(r, rhs_index);
    acc = paste_operands(std::move(acc), std::move(rhs.tokens), r.expansion);
    last = rhs.last;
  }
  for (const Token &tok : acc) builder.append(tok);
  return last + 1;
}

// Stringize a #parameter.
std::optional<std::size_t> Substitution::substitute_stringized(const Replacement &r, std::size_t i,
                                                               ReplacementBuilder &builder) {
  const Token &name = token_at(r.body, i + 1);
  if (!r.body[i].is_punct(Punct::Hash) || name.category != TokenCategory::Identifier) return std::nullopt;
  const auto *arg = find_arg(r.args, name.ident_id());
  if (!arg) return std::nullopt;
  builder.append(stringize(r.body[i], arg->unexpanded, r.expansion));
  return i + 2;
}

// Substitute a parameter with its argument, macro-expanding the argument first.
std::optional<std::size_t> Substitution::substitute_argument(const Replacement &r, std::size_t i,
                                                             ReplacementBuilder &builder) {
  if (r.body[i].category != TokenCategory::Identifier) return std::nullopt;
  auto *arg = find_arg(r.args, r.body[i].ident_id());
  if (!arg) return std::nullopt;
  builder.append_expansion(substitute_argument_tokens(prescan_argument(*arg), r.body[i], r.expansion), r.body[i]);
  return i + 1;
}

std::span<Token> Substitution::prescan_argument(MacroArg &arg) {
  if (!arg.expanded) arg.expanded = _expand(arg.unexpanded);
  return *arg.expanded;
}

} // namespace pepp::tc::c
