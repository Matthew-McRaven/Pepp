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

#include <optional>
#include <variant>
#include <vector>
#include "core/langs/c/ast/expression.hpp"
#include "core/langs/c/parse/attribute_specifier.hpp"
#include "core/langs/c/parse/parameters.hpp"
#include "core/langs/c/parse/parser_state.hpp"
#include "core/langs/c/parse/parser_tokens.hpp"
#include "core/langs/c/parse/scope.hpp"
#include "core/langs/c/types/type_table.hpp"

namespace pepp::tc::c {

// One level of pointer indirection in a declarator.
struct PointerDeclarator {
  TypeQualifiers qualifiers = {};
  // The '*'.
  SourceSite site;
};

// One pair of array brackets.
struct ArrayDeclarator {
  // Owned by the long arena. Null for empty brackets and for '[*]'.
  const Expression *bound = nullptr;
  // True for '[*]'.
  bool is_star = false;
  // Qualifiers in the brackets.
  TypeQualifiers qualifiers = {};
  // True if the brackets contain 'static'.
  bool is_static = false;
  // The '['.
  SourceSite site;
};

// One parenthesized parameter list.
struct FunctionDeclarator {
  ParameterList list;
  // The '('.
  SourceSite site;
};

using DeclaratorChunk = std::variant<PointerDeclarator, ArrayDeclarator, FunctionDeclarator>;

struct Declarator {
  // Unset in an abstract declarator.
  std::optional<Token> name = {};
  // The first chunk is nearest to the name, so apply the last one to the base type first.
  std::vector<DeclaratorChunk> chunks;
  // The attributes after the name and any GNU attributes before it, which appertain to the declared entity (C23
  // 6.7.6p5).
  AttributeSpecifiers attributes = {};
};

// Whether a declarator may omit its name.
enum class DeclaratorName : u8 { Required, Optional };

// <declarator> ::= ('*' [<attribute-specifier-sequence>] (<gnu-attribute> | <type-qualifier>)*)*
//                  [<identifier> [<attribute-specifier-sequence>] | '(' <gnu-attributes> <declarator> ')']
//                  (<suffix> [<attribute-specifier-sequence>])* (C23 6.7.6)
// <suffix> ::=
//     '[' ('static' | <type-qualifier>)* [<assignment-expression> | '*'] ']' | '(' [<parameter-type-list>] ')'
// Returns the declarator's chunks and any identifier. Consume a token before calling, since errors for missing
// syntax point just past it.
Declarator parse_declarator(ParserState &parser, DeclaratorName name_rule);

} // namespace pepp::tc::c
