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
#include "core/langs/c/pp/error.hpp"
#include "core/langs/c/pp/token_util.hpp"

namespace pepp::tc::c {
namespace {

using lex::TokenCategory;

// Join tokens into a string literal, escaping \ and " only in string, character, and invalid tokens (e.g., an unclosed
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
  tok.line = hash_tok.line;
  tok.set_flag(lex::TokenFlag::AtBol, hash_tok.at_bol());
  tok.set_flag(lex::TokenFlag::HasSpace, hash_tok.has_space());
  tok.expansion = _expansion;
  return tok;
}

Token Substitution::paste_tokens(const Token &lhs, const Token &rhs) {
  std::string combined;
  combined.reserve(lhs.text.size() + rhs.text.size());
  combined.append(lhs.text);
  combined.append(rhs.text);
  auto lexed = lex_single_token(_ctx, combined, _ctx.short_arena());
  if (!lexed || lexed->category == TokenCategory::Invalid) {
    report_error(_ctx, {{lhs.location, _expansion}, PPBinaryError::InvalidPaste, lhs.text, rhs.text});
    return lhs;
  }
  Token tok = *lexed;
  tok.location = lhs.location;
  tok.line = lhs.line;
  tok.set_flag(lex::TokenFlag::AtBol, lhs.at_bol());
  tok.set_flag(lex::TokenFlag::HasSpace, lhs.has_space());
  tok.expansion = _expansion;
  return tok;
}

Token Substitution::stamp(Token tok) const {
  tok.expansion = _expansion;
  return tok;
}

std::vector<Token> Substitution::receive_argument(std::span<const Token> tokens, const Token &parameter) {
  struct Received {
    ExpansionID written;
    ExpansionID entry;
  };
  std::vector<Received> received;
  std::vector<Token> out(tokens.begin(), tokens.end());
  for (Token &tok : out) {
    auto it = std::ranges::find(received, tok.expansion, &Received::written);
    if (it == received.end()) {
      const auto entry = _ctx.locations().add_expansion({.kind = ExpansionKind::Argument,
                                                         .call_site = parameter.location,
                                                         .line = parameter.line,
                                                         .parent = _expansion,
                                                         .parameter = parameter.ident_id(),
                                                         .written = tok.expansion});
      received.push_back({tok.expansion, entry});
      it = received.end() - 1;
    }
    tok.expansion = it->entry;
  }
  return out;
}

// The tokens placed by a substitution, and the space owed to the next one.
class Substitution::Placer {
public:
  void place(Token tok) {
    if (_pending_space) tok.set_flag(lex::TokenFlag::HasSpace);
    _pending_space = false;
    _out.push_back(tok);
  }
  // Place the expansion of a parameter or __VA_OPT__, giving its leading space to the first token placed.
  void place_expansion(std::span<const Token> expanded, const Token &replaced) {
    if (expanded.empty()) _pending_space |= replaced.has_space();
    for (std::size_t i = 0; i < expanded.size(); ++i) {
      Token tok = expanded[i];
      if (i == 0) tok.set_flag(lex::TokenFlag::HasSpace, replaced.has_space());
      place(tok);
    }
  }
  // Give the first token the space before the operand, as for a parameter. An empty operand passes that space on.
  void take_space(std::vector<Token> &operand, const Token &replaced) {
    if (operand.empty()) _pending_space |= replaced.has_space();
    else operand.front().set_flag(lex::TokenFlag::HasSpace, replaced.has_space());
  }
  std::vector<Token> finish() { return std::move(_out); }

private:
  std::vector<Token> _out;
  // An empty parameter or __VA_OPT__ passes its leading space to the next placed token.
  bool _pending_space = false;
};

namespace {

// Returns the argument bound to the parameter with an identifier ID, or null if there is none.
MacroArg *find_arg(std::vector<MacroArg> &args, u32 id) {
  for (auto &arg : args)
    if (arg.ident_id == id) return &arg;
  return nullptr;
}

// Returns the token at an index, or null past the end.
const Token *token_ptr(std::span<const Token> tokens, std::size_t i) {
  return i < tokens.size() ? &tokens[i] : nullptr;
}

} // namespace

std::vector<Token> Substitution::run(const Macro &macro, std::span<const Token> body, std::vector<MacroArg> &args,
                                     ExpansionID expansion) {
  // Expanding an argument can run another substitution, so restore the outer expansion afterward.
  const ExpansionID outer = std::exchange(_expansion, expansion);
  auto result = substitute({macro, body, args});
  _expansion = outer;
  return result;
}

std::vector<Token> Substitution::substitute(const Replacement &r) {
  Placer placer;
  for (std::size_t i = 0; i < r.body.size();) i = place_at(r, i, placer);
  return placer.finish();
}

std::size_t Substitution::place_at(const Replacement &r, std::size_t i, Placer &placer) {
  if (const auto resume = place_va_opt(r, i, placer)) return *resume;
  if (const auto resume = place_gnu_comma(r, i, placer)) return *resume;
  if (const auto resume = place_paste_chain(r, i, placer)) return *resume;
  if (const auto resume = place_stringized(r, i, placer)) return *resume;
  if (const auto resume = place_argument(r, i, placer)) return *resume;
  placer.place(stamp(r.body[i]));
  return i + 1;
}

// Returns true if the variadic arguments are empty. Expands them first, so an argument that expands to nothing counts.
bool Substitution::va_is_empty(std::vector<MacroArg> &args) {
  for (auto &arg : args)
    if (arg.is_va_args) return expand_arg(arg).empty();
  return true;
}

// Expand a C23 __VA_OPT__(...) operand only when __VA_ARGS__ is non-empty.
std::optional<std::size_t> Substitution::place_va_opt(const Replacement &r, std::size_t i, Placer &placer) {
  const Token *next = token_ptr(r.body, i + 1);
  if (!r.macro.is_variadic() || !r.body[i].is_ident(ReservedIdent::VaOpt) || !next || !next->is_punct(Punct::LParen))
    return std::nullopt;
  const std::size_t first = i + 2;
  std::size_t end = first;
  int depth = 1;
  for (; end < r.body.size(); ++end) {
    if (r.body[end].is_punct(Punct::LParen)) ++depth;
    else if (r.body[end].is_punct(Punct::RParen) && --depth == 0) break;
  }
  std::vector<Token> operand;
  if (!va_is_empty(r.args)) operand = substitute({r.macro, r.body.subspan(first, end - first), r.args});
  placer.place_expansion(operand, r.body[i]);
  return end < r.body.size() ? end + 1 : end;
}

// For , ## __VA_ARGS__ with empty variadic arguments, GNU drops the comma.
std::optional<std::size_t> Substitution::place_gnu_comma(const Replacement &r, std::size_t i, Placer &placer) {
  const Token *paste = token_ptr(r.body, i + 1);
  const Token *va_name = token_ptr(r.body, i + 2);
  if (!r.macro.is_variadic() || !r.body[i].is_punct(Punct::Comma) || !paste || !paste->is_punct(Punct::Hash2) ||
      !va_name || !va_name->is_ident(*r.macro.va_args_id))
    return std::nullopt;
  const auto *va = find_arg(r.args, *r.macro.va_args_id);
  if (va && !va->tokens.empty()) {
    placer.place(stamp(r.body[i]));
    placer.place_expansion(receive_argument(va->tokens, *va_name), *va_name);
  }
  return i + 3;
}

// Returns the unexpanded tokens of a paste operand (i.e., a parameter, a #parameter, or one token) and where it ends.
Substitution::Operand Substitution::read_operand(const Replacement &r, std::size_t i) {
  const Token &t = r.body[i];
  const Token *name = token_ptr(r.body, i + 1);
  if (t.is_punct(Punct::Hash) && name && name->category == TokenCategory::Ident) {
    if (const auto *arg = find_arg(r.args, name->ident_id())) return {{stringize(t, arg->tokens)}, i + 1};
  }
  if (t.category == TokenCategory::Ident) {
    if (const auto *arg = find_arg(r.args, t.ident_id())) return {receive_argument(arg->tokens, t), i};
  }
  return {{stamp(t)}, i};
}

std::vector<Token> Substitution::paste_operands(std::vector<Token> lhs, std::vector<Token> rhs,
                                                const Token &rhs_replaced, Placer &placer) {
  if (lhs.empty()) {
    placer.take_space(rhs, rhs_replaced);
    return rhs;
  }
  if (!rhs.empty()) {
    lhs.back() = paste_tokens(lhs.back(), rhs.front());
    lhs.insert(lhs.end(), rhs.begin() + 1, rhs.end());
  }
  return lhs;
}

// Paste lhs ## rhs, including chains (e.g., a ## b ## c) and empty operands.
std::optional<std::size_t> Substitution::place_paste_chain(const Replacement &r, std::size_t i, Placer &placer) {
  const Token &t = r.body[i];
  const Token *next = token_ptr(r.body, i + 1);
  std::size_t operand_end = i;
  if (t.is_punct(Punct::Hash) && next && next->category == TokenCategory::Ident && find_arg(r.args, next->ident_id()))
    operand_end = i + 1;
  const Token *after_operand = token_ptr(r.body, operand_end + 1);
  if (!after_operand || !after_operand->is_punct(Punct::Hash2)) return std::nullopt;

  Operand first = read_operand(r, i);
  placer.take_space(first.tokens, t);
  std::vector<Token> acc = std::move(first.tokens);
  std::size_t last = first.last;
  while (token_ptr(r.body, last + 1) && r.body[last + 1].is_punct(Punct::Hash2)) {
    const Token *rhs_replaced = token_ptr(r.body, last + 2);
    if (!rhs_replaced) {
      ++last;
      break;
    }
    Operand rhs = read_operand(r, last + 2);
    acc = paste_operands(std::move(acc), std::move(rhs.tokens), *rhs_replaced, placer);
    last = rhs.last;
  }
  for (const Token &tok : acc) placer.place(tok);
  return last + 1;
}

// Stringize a #parameter.
std::optional<std::size_t> Substitution::place_stringized(const Replacement &r, std::size_t i, Placer &placer) {
  const Token *name = token_ptr(r.body, i + 1);
  if (!r.body[i].is_punct(Punct::Hash) || !name || name->category != TokenCategory::Ident) return std::nullopt;
  const auto *arg = find_arg(r.args, name->ident_id());
  if (!arg) return std::nullopt;
  placer.place(stringize(r.body[i], arg->tokens));
  return i + 2;
}

// Substitute a parameter with its argument, macro-expanding the argument first.
std::optional<std::size_t> Substitution::place_argument(const Replacement &r, std::size_t i, Placer &placer) {
  if (r.body[i].category != TokenCategory::Ident) return std::nullopt;
  auto *arg = find_arg(r.args, r.body[i].ident_id());
  if (!arg) return std::nullopt;
  placer.place_expansion(receive_argument(expand_arg(*arg), r.body[i]), r.body[i]);
  return i + 1;
}

std::span<Token> Substitution::expand_arg(MacroArg &arg) {
  if (!arg.expanded) arg.expanded = _expand(_ctx.short_arena().copy_array(std::span<const Token>(arg.tokens)));
  return *arg.expanded;
}

} // namespace pepp::tc::c
