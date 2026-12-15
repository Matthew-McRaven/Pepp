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

#pragma once

#include <cstddef>
#include <functional>
#include <optional>
#include <span>
#include <vector>
#include "core/langs/c/context.hpp"
#include "core/langs/c/lex/lexer.hpp"
#include "core/langs/c/lex/token.hpp"
#include "core/langs/c/pp/macro.hpp"

namespace pepp::tc::c {

// The substitution of call arguments into a replacement list.
class Substitution {
public:
  // Expands macros in a list of tokens, as needed to prescan an argument.
  using Expander = std::function<std::span<Token>(std::span<Token>)>;
  Substitution(CompileContext &ctx, Expander expand);

  // Returns the replacement list with arguments substituted. Must be passed a macro's whole replacement list or a
  // __VA_OPT__ operand. Errors cite the expansion directly, since none of its tokens exist yet to supply it.
  std::vector<Token> run(const Macro &macro, std::span<const Token> body, std::span<MacroArg> args,
                         ExpansionID expansion);

private:
  class ReplacementBuilder;
  // The replacement list, or __VA_OPT__ operand, being substituted.
  struct Replacement {
    const Macro &macro;
    std::span<const Token> body;
    std::span<MacroArg> args;
    ExpansionID expansion;
  };
  // The tokens of a paste operand, and the index of the body token where it ends.
  struct Operand {
    std::vector<Token> tokens;
    std::size_t last;
  };

  std::vector<Token> substitute(const Replacement &r);
  // Apply the first matching rule and return the index where substitution resumes.
  std::size_t substitute_at(const Replacement &r, std::size_t i, ReplacementBuilder &builder);
  // Each rule returns where scanning resumes, or nothing if it does not match.
  std::optional<std::size_t> substitute_va_opt(const Replacement &r, std::size_t i, ReplacementBuilder &builder);
  std::optional<std::size_t> substitute_gnu_comma(const Replacement &r, std::size_t i, ReplacementBuilder &builder);
  std::optional<std::size_t> substitute_paste_chain(const Replacement &r, std::size_t i, ReplacementBuilder &builder);
  std::optional<std::size_t> substitute_stringized(const Replacement &r, std::size_t i, ReplacementBuilder &builder);
  std::optional<std::size_t> substitute_argument(const Replacement &r, std::size_t i, ReplacementBuilder &builder);
  Operand read_operand(const Replacement &r, std::size_t i);
  // Returns a copy of a token marked as produced by the current expansion.
  static Token stamp(Token tok, ExpansionID expansion);
  // Returns the tokens of an argument, each marked as received by the parameter replaced. Tokens sharing a prior
  // expansion share one Argument entry.
  std::vector<Token> receive_argument(std::span<const Token> tokens, const Token &parameter, ExpansionID expansion);
  // Paste the last token of the left operand to the first of the right, and keep the rest of both.
  std::vector<Token> paste_operands(std::vector<Token> lhs, std::vector<Token> rhs, const Token &rhs_replaced,
                                    ExpansionID expansion, ReplacementBuilder &builder);
  bool va_is_empty(std::span<MacroArg> args);
  Token stringize(const Token &hash_tok, std::span<const Token> arg, ExpansionID expansion);
  Token paste_tokens(const Token &lhs, const Token &rhs, ExpansionID expansion);
  std::span<Token> prescan_argument(MacroArg &arg);

  CompileContext &_ctx;
  Expander _expand;
};

} // namespace pepp::tc::c
