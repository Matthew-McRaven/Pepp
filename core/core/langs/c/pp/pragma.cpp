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

#include "core/langs/c/pp/pragma.hpp"
#include <string_view>
#include "core/langs/c/pp/source_stack.hpp"

namespace pepp::tc::c {

PragmaOperand read_pragma_operand(SourceStack &sources) {
  constexpr bool (*predicates[])(const Token &) = {
      [](const Token &tok) { return tok.is_punct(Punct::LParen); },
      [](const Token &tok) { return tok.category == lex::TokenCategory::String; },
      [](const Token &tok) { return tok.is_punct(Punct::RParen); },
  };
  PragmaOperand operand;
  for (const auto matches : predicates) {
    const auto pulled = sources.pull();
    const Token &tok = *pulled.tok;
    if (tok.is_eof()) {
      sources.unpull(pulled);
      return operand;
    }
    operand.tokens.push_back(tok);
    if (!matches(tok)) return operand;
  }
  operand.complete = true;
  return operand;
}

std::string destringize(const Token &str) {
  std::string text = "#pragma ";
  std::string_view body = str.text.substr(str.text.find('"') + 1);
  body.remove_suffix(1);
  for (std::size_t i = 0; i < body.size(); ++i) {
    if (body[i] == '\\' && i + 1 < body.size() && (body[i + 1] == '\\' || body[i + 1] == '"')) ++i;
    text.push_back(body[i]);
  }
  return text;
}

} // namespace pepp::tc::c
