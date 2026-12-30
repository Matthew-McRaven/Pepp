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
#include <utility>
#include "core/langs/c/pp/invocation.hpp"
#include "core/langs/c/pp/preproc.hpp"
#include "core/langs/c/pp/span_cursor.hpp"
#include "core/langs/c/pp/synthetic_token.hpp"

namespace pepp::tc::c {

using lex::TokenCategory;

namespace {

// Replace the operator with a synthetic integer. Leave the first mismatching token pending.
Token *read_defined(CompileContext &ctx, SourceStack &sources, const MacroTable &macros, const Token &defined_tok) {
  auto name = sources.read();
  const bool has_paren = name.tok->is_punct(Punct::LParen);
  if (has_paren) name = sources.read();
  const bool has_name = name.tok->category == TokenCategory::Identifier;
  if (!has_name) {
    report_error(ctx, {defined_tok, PPNullaryError::ExpectedMacroNameAfterDefined});
    sources.put_back(name);
  }
  if (has_paren) {
    if (has_name && sources.peek()->is_punct(Punct::RParen)) sources.read();
    else report_error(ctx, {defined_tok, PPNullaryError::ExpectedRParenAfterDefined});
  }
  return make_synthetic_int(ctx.short_arena(), defined_tok, has_name && macros.contains(*name.tok) ? 1 : 0);
}

} // namespace

std::span<Token> Preprocessor::expand_tokens(std::span<const Token> tokens) {
  const auto expanded = expand_until_eof(tokens, ExpansionMode::Ordinary);
  return _ctx.short_arena().copy_array(std::span<const Token>(expanded));
}

std::vector<Token> Preprocessor::expand_until_eof(std::span<const Token> tokens, ExpansionMode mode) {
  std::vector<Token> list(tokens.begin(), tokens.end());
  list.push_back(eof_token());
  _sources.push_tokens(_ctx.short_arena().copy_array(std::span<const Token>(list)));
  std::vector<Token> out;
  for (Token *tok = _sources.read().tok; !tok->is_eof(); tok = _sources.read().tok) {
    // C23 6.10.1p13 leaves a 'defined' produced by a macro undefined. Evaluate it, as GCC does.
    if (mode == ExpansionMode::Conditional && tok->is_ident(PPIdent::Defined))
      tok = read_defined(_ctx, _sources, _macros, *tok);
    else if (try_expand(tok)) continue;
    out.push_back(*tok);
  }
  _sources.pop_tokens();
  return out;
}

bool Preprocessor::try_expand(Token *tok) {
  if (tok->category != TokenCategory::Identifier || tok->dont_expand()) return false;
  Macro *macro = _macros.find(*tok);
  if (!macro) return false;
  if (macro->disabled) {
    tok->set_dont_expand();
    return false;
  }

  if (macro->builtin != BuiltinMacro::None) {
    auto *replacement = expand_builtin(macro->builtin, tok);
    if (tok->has_flag(TokenFlag::Diagnosed)) replacement->set_flag(TokenFlag::Diagnosed);
    _sources.push_tokens(std::span<Token>(replacement, 1));
    return true;
  }

  std::vector<MacroArg> args;
  std::vector<std::span<Token>> pragmas;
  if (macro->function_like) {
    if (!_sources.peek()->is_punct(Punct::LParen)) return false;
    const Token &lparen = *_sources.read().tok;
    auto collected = collect_args(_sources, _directives, _ctx, *tok, lparen);
    if (!collected.argument_tokens) {
      tok->set_flag(TokenFlag::Diagnosed);
      push_pragmas(collected.pragmas);
      return false;
    }
    args = bind_macro_args(_ctx, *macro, *tok, *collected.argument_tokens);
    pragmas = std::move(collected.pragmas);
  }
  const ExpansionID expansion = _ctx.locations().add_expansion(
      MacroExpansion{.invocation_site = tok->location, .parent = tok->expansion, .macro_name = tok->ident_id()});
  queue_replacement(*macro, _subst.run(*macro, macro->body, args, expansion), tok);
  push_pragmas(pragmas);
  return true;
}

void Preprocessor::push_pragmas(std::span<const std::span<Token>> pragmas) {
  // The first pragma leaves first, so it goes on top.
  for (auto it = pragmas.rbegin(); it != pragmas.rend(); ++it)
    _sources.push_tokens(*it, {.disable_macro_expansion = true});
}

void Preprocessor::queue_replacement(Macro &macro, SubstitutedList body, Token *call) {
  if (body.has_trailing_space) _sources.add_space_to_next();
  if (body.tokens.empty()) {
    Token *stop = _sources.peek();
    if (call->has_space()) stop->set_flag(lex::TokenFlag::HasSpace);
    // A # after an empty expansion did not start its line, so it must not start a directive.
    if (call->at_bol() && !stop->is_punct(Punct::Hash)) stop->set_flag(lex::TokenFlag::AtBol);
    return;
  }
  body.tokens.front().set_flag(lex::TokenFlag::AtBol, call->at_bol());
  if (call->has_space()) body.tokens.front().set_flag(lex::TokenFlag::HasSpace);
  if (call->has_flag(TokenFlag::Diagnosed)) {
    for (auto &token : body.tokens) token.set_flag(TokenFlag::Diagnosed);
  }
  _sources.push_expansion(_ctx.short_arena().copy_array(std::span<const Token>(body.tokens)), macro);
}

} // namespace pepp::tc::c
