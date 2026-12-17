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

#include <expected>
#include <vector>
#include "core/langs/c/ast/translation_unit.hpp"
#include "core/langs/c/parse/parser_error.hpp"
#include "core/langs/c/parse/parser_tokens.hpp"
#include "core/langs/c/parse/scope.hpp"

namespace pepp::tc::c {

// Run the reader after each ',', then require ';'. Stops at the first failure. The caller must have read the first
// declarator.
template <class Read> std::expected<void, ParseError> read_remaining_declarators(ParserTokens &tokens, Read read) {
  std::expected<void, ParseError> result = {};
  while (result && match(tokens, Punct::Comma)) result = read();
  if (!result) return result;
  else return read_punct(tokens, Punct::Semi);
}

// <init-declarator-list> ';' and <member-declarator-list> ';' (C23 6.7, 6.7.2.1)
// Run the reader for the first declarator and after each ',', then require ';'. Stops at the first failure.
template <class Read> std::expected<void, ParseError> read_declarator_list(ParserTokens &tokens, Read read) {
  if (const auto first = read(); !first) return first;
  else return read_remaining_declarators(tokens, read);
}

// <declaration> ::= <declaration-specifiers> [<init-declarator-list>] ';' | <static_assert-declaration> (C23 6.7)
// <function-definition> ::= <declaration-specifiers> <declarator> <function-body> (C23 6.9.1)
// Read either one, add its names to the innermost scope, and append any objects and functions.
std::expected<void, ParseError> read_declaration(ParserTokens &tokens, CompileContext &ctx, ScopedSymbolTable &symbols,
                                                 std::vector<Declaration> &declarations);

} // namespace pepp::tc::c
