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

#include "core/langs/c/pp/invocation.hpp"
#include <utility>
#include "core/langs/c/context.hpp"
#include "core/langs/c/pp/directive_processor.hpp"
#include "core/langs/c/pp/error.hpp"
#include "core/langs/c/pp/source_stack.hpp"

namespace pepp::tc::c {
namespace {

// Replay the opening parenthesis and collected arguments as ordinary tokens.
void replay_unterminated(SourceStack &sources, const Token &lparen, std::span<const Token> argument_tokens) {
  std::vector<Token> plain{lparen};
  plain.insert(plain.end(), argument_tokens.begin(), argument_tokens.end());
  sources.replay(plain);
}

} // namespace

CollectedArgs collect_args(SourceStack &sources, DirectiveProcessor &directives, CompileContext &ctx,
                           const Token &call, const Token &lparen) {
  std::vector<Token> argument_tokens;
  std::vector<std::span<Token>> pragmas;
  int depth = 0;
  // Pop an included file that ends inside the arguments. The file holding the call ends the invocation instead.
  const u32 call_depth = sources.include_depth();
  for (auto input = sources.read(); depth != 0 || !input.tok->is_punct(Punct::RParen); input = sources.read()) {
    Token *tok = input.tok;
    if (tok->is_eof()) {
      if (input.origin == SourceStack::TokenOrigin::File && sources.include_depth() > call_depth) {
        sources.leave_include();
        continue;
      }
      report_error(ctx, {call, PPUnaryError::UnterminatedInvocation, call.text});
      sources.put_back(input);
      replay_unterminated(sources, lparen, argument_tokens);
      return {std::nullopt, std::move(pragmas)};
    }
    if (input.starts_directive()) {
      if (const auto pragma = directives.run_directive(*tok)) pragmas.push_back(*pragma);
      continue;
    }
    if (tok->at_bol()) {
      tok->set_flag(lex::TokenFlag::AtBol, false);
      tok->set_flag(lex::TokenFlag::HasSpace);
    }
    argument_tokens.push_back(*tok);
    if (tok->is_punct(Punct::LParen)) ++depth;
    else if (tok->is_punct(Punct::RParen)) --depth;
  }
  return {ctx.short_arena().copy_array(std::span<const Token>(argument_tokens)), std::move(pragmas)};
}

} // namespace pepp::tc::c
