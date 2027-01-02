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

struct SubstitutedList {
  std::vector<Token> tokens;
  // Set if a placemarker after the last token leaves white space for the next token.
  bool has_trailing_space = false;
};

// The substitution of arguments into a replacement list.
class Substitution {
public:
  // Expands macros in a list of tokens, as needed to prescan an argument.
  using Expander = std::function<std::span<Token>(std::span<const Token>)>;
  Substitution(CompileContext &ctx, Expander expand);

  // Returns the replacement list with arguments substituted. Callers must pass the macro's whole replacement list.
  SubstitutedList run(const Macro &macro, std::span<const Token> body, std::span<MacroArg> args, ExpansionID expansion);

private:
  // The replacement list, or __VA_OPT__ operand, being substituted.
  struct Replacement {
    const Macro &macro;
    std::span<const Token> body;
    std::span<MacroArg> args;
    ExpansionID expansion;
  };

  // Append the replacement list with arguments substituted, and a placemarker for each empty operand.
  void substitute(const Replacement &r, std::vector<Token> &out);
  // Append the replacement of , ## __VA_ARGS__ at an index and return the index after it, or nullopt on other tokens.
  std::optional<std::size_t> substitute_gnu_comma(const Replacement &r, std::size_t i, std::vector<Token> &out);
  // Append the substitution of the operand starting at an index, and return the index after the operand.
  std::size_t append_operand(const Replacement &r, std::size_t i, std::vector<Token> &out);
  static Token with_expansion(Token tok, ExpansionID expansion);
  // Append the argument, sharing one substitution entry per prior expansion.
  void append_argument(std::span<const Token> tokens, const Token &parameter, ExpansionID expansion,
                       std::vector<Token> &out);
  bool va_is_empty(std::span<MacroArg> args);
  Token stringize(const Token &hash_tok, std::span<const Token> arg, ExpansionID expansion);
  Token paste_tokens(const Token &lhs, const Token &rhs, ExpansionID expansion);
  std::span<Token> prescan_argument(MacroArg &arg);

  CompileContext &_ctx;
  Expander _expand;
};

} // namespace pepp::tc::c
