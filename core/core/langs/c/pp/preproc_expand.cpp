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
#include "core/langs/c/pp/preproc.hpp"

namespace pepp::tc::c {

using lex::TokenCategory;

std::span<Token> Preprocessor::expand_tokens(std::span<Token> tokens) {
  const auto expanded = expand_bounded(tokens, ExpansionMode::Ordinary);
  return _ctx.short_arena().copy_array(std::span<const Token>(expanded));
}

std::vector<Token> Preprocessor::read_const_expr(std::span<Token> tokens) {
  return expand_bounded(tokens, ExpansionMode::Conditional);
}

std::vector<Token> Preprocessor::expand_bounded(std::span<Token> tokens, ExpansionMode mode) {
  _sources.begin_bounded(tokens);
  std::vector<Token> out;
  for (;;) {
    Token *tok = _sources.pull().tok;
    if (tok->is_eof()) break;
    if (mode == ExpansionMode::Conditional && tok->is_ident(ReservedIdent::Defined)) tok = read_defined(tok);
    else if (try_expand(tok)) continue;
    out.push_back(*tok);
  }
  _sources.finish_bounded();
  return out;
}

bool Preprocessor::try_expand(Token *tok) {
  if (tok->category != TokenCategory::Ident || tok->dont_expand()) return false;
  Macro *macro = _macros.find(*tok);
  if (!macro) return false;
  if (macro->locked) {
    tok->set_dont_expand();
    return false;
  }

  if (macro->builtin != Builtin::None) {
    _sources.push_ordinary(std::span<Token>(expand_builtin(macro->builtin, tok), 1));
    return true;
  }

  std::vector<MacroArg> args;
  std::vector<std::span<Token>> pragmas;
  if (macro->function_like) {
    if (!_sources.peek()->is_punct(Punct::LParen)) return false;
    Token *lparen = _sources.pull().tok;
    auto collected = collect_args(tok, lparen);
    if (!collected.run) {
      push_pragmas(collected.pragmas);
      return false;
    }
    args = read_args(*macro, tok, *collected.run);
    pragmas = std::move(collected.pragmas);
  }
  const ExpansionID expansion = _ctx.locations().add_expansion(
      MacroExpansion{.call_site = tok->location, .parent = tok->expansion, .macro_name = tok->ident_id()});
  push_expansion(macro, _subst.run(*macro, macro->body, args, expansion), tok);
  push_pragmas(pragmas);
  return true;
}

// Puts back the parenthesis and the tokens read after it.
void Preprocessor::refeed_unterminated(Token *lparen, const std::vector<Token> &run) {
  std::vector<Token> plain{*lparen};
  plain.insert(plain.end(), run.begin(), run.end());
  _sources.replay(plain);
}

// Reads the arguments of an invocation as one run of tokens, executing directives between them while the file
// supplies the tokens. Returns the run without the closing parenthesis, which is unset when the invocation is
// unterminated, and the pragmas read among the arguments.
Preprocessor::CollectedArgs Preprocessor::collect_args(Token *call, Token *lparen) {
  std::vector<Token> run;
  std::vector<std::span<Token>> pragmas;
  int depth = 0;
  // Pop an included file that ends inside the arguments. The file holding the call ends the invocation instead.
  const u32 call_depth = _sources.include_depth();
  for (;;) {
    const auto pulled = _sources.pull();
    Token *tok = pulled.tok;
    if (tok->is_eof()) {
      if (pulled.origin == SourceStack::TokenOrigin::File && _sources.include_depth() > call_depth) {
        _sources.leave_include();
        continue;
      }
      report_error(_ctx, {*call, PPUnaryError::UnterminatedInvocation, call->text});
      _sources.unpull(pulled);
      refeed_unterminated(lparen, run);
      return {std::nullopt, std::move(pragmas)};
    }
    if (pulled.origin == SourceStack::TokenOrigin::File && tok->starts_directive()) {
      if (const auto pragma = run_directive(tok)) pragmas.push_back(*pragma);
      continue;
    }
    if (depth == 0 && tok->is_punct(Punct::RParen))
      return {_ctx.short_arena().copy_array(std::span<const Token>(run)), std::move(pragmas)};
    if (tok->at_bol()) {
      tok->set_flag(lex::TokenFlag::AtBol, false);
      tok->set_flag(lex::TokenFlag::HasSpace);
    }
    run.push_back(*tok);
    if (tok->is_punct(Punct::LParen)) ++depth;
    else if (tok->is_punct(Punct::RParen)) --depth;
  }
}

void Preprocessor::push_pragmas(std::span<const std::span<Token>> pragmas) {
  // The first pragma leaves first, so it goes on top.
  for (auto it = pragmas.rbegin(); it != pragmas.rend(); ++it) _sources.push_verbatim(*it);
}

// Splits the run collected by collect_args at its top-level commas.
std::vector<MacroArg> Preprocessor::read_args(const Macro &macro, Token *call, std::span<const Token> remaining) {
  std::vector<MacroArg> args;
  auto stop = BalancedStop::Exhausted;

  for (const IdentID parameter : macro.params) {
    if (!args.empty()) {
      if (stop == BalancedStop::Comma) remaining = remaining.subspan(1);
      else report_error(_ctx, {*call, PPUnaryError::TooFewArguments, call->text});
    }
    const auto arg = scan_balanced_prefix(remaining, CommaHandling::Stop);
    args.push_back({parameter, arg.tokens});
    remaining = remaining.subspan(arg.tokens.size());
    stop = arg.stop;
  }

  if (macro.is_variadic()) {
    if (stop == BalancedStop::Comma) remaining = remaining.subspan(1);
    args.push_back({macro.va_args_id, remaining, std::nullopt, true});
  } else if (!remaining.empty()) {
    report_error(_ctx, {*call, PPUnaryError::TooManyArguments, call->text});
  }
  return args;
}

// Pushes an expansion ahead of the token after the call. An empty expansion copies the call's spacing onto that token.
void Preprocessor::push_expansion(Macro *macro, std::vector<Token> body, Token *call) {
  if (body.empty()) {
    Token *stop = _sources.peek();
    if (call->has_space()) stop->set_flag(lex::TokenFlag::HasSpace);
    // A # after an empty expansion did not start its line, so it must not start a directive.
    if (call->at_bol() && !stop->is_punct(Punct::Hash)) stop->set_flag(lex::TokenFlag::AtBol);
    return;
  }
  body.front().set_flag(lex::TokenFlag::AtBol, call->at_bol());
  body.front().set_flag(lex::TokenFlag::HasSpace, call->has_space());
  _sources.push_ordinary(_ctx.short_arena().copy_array(std::span<const Token>(body)), macro);
}

} // namespace pepp::tc::c
