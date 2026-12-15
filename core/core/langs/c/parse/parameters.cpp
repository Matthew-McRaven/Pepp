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

#include <optional>
#include "core/langs/c/lex/token_enum.hpp"
#include "core/langs/c/parse/declaration_specifiers.hpp"
#include "core/langs/c/parse/declarator.hpp"
#include "core/langs/c/parse/parameters.hpp"
#include "core/langs/c/parse/type_derivation.hpp"

namespace pepp::tc::c {

namespace {

// A function prototype scope (C23 6.2.1p4).
struct PrototypeScope {
  explicit PrototypeScope(ScopedSymbolTable &symbols) : symbols(symbols) { symbols.push_scope(); }
  ~PrototypeScope() { symbols.pop(); }
  PrototypeScope(const PrototypeScope &) = delete;
  PrototypeScope &operator=(const PrototypeScope &) = delete;

  ScopedSymbolTable &symbols;
};

// Consume one parameter declaration and declare any name in the innermost scope. Returns the adjusted parameter.
std::expected<Parameter, ParseError> read_parameter(ParserTokens &tokens, CompileContext &ctx,
                                                    ScopedSymbolTable &symbols) {
  const auto properties = read_declaration_specifiers(tokens, ctx, symbols);
  if (!properties) return std::unexpected(properties.error());
  // C23 6.7.6.3p2
  else if (properties->storage != StorageSpecifier::None && properties->storage != StorageSpecifier::Register)
    return std::unexpected(ParseError{ParseErrorCode::ParameterStorage, properties->storage_site});
  const auto declarator = read_declarator(tokens, ctx, symbols, DeclaratorName::Optional);
  if (!declarator) return std::unexpected(declarator.error());
  const auto type = derive_parameter_type(properties->type, declarator->operations, ctx);
  if (!type) return std::unexpected(type.error());
  else if (!declarator->name) return Parameter{{}, *type};

  const Token &name = *declarator->name;
  // Parameters have no linkage, so C23 6.7p3 forbids declaring one twice in a scope.
  if (const auto *previous = symbols.lookup_innermost(name.ident_id()))
    return std::unexpected(ParseError{.code = ParseErrorCode::DuplicateParameter,
                                      .site = name,
                                      .quoted_text = name.text,
                                      .previous_site = site_of(*previous)});
  symbols.define(name.ident_id(), ObjectName{*type, name});
  return Parameter{name.ident_id(), *type};
}

// Returns true for a list of one unnamed, unqualified void (C23 6.7.6.3p9, J.2).
bool is_sole_void(const ParameterList &list) {
  if (list.parameters.size() != 1 || list.prototype != Prototype::Fixed) return false;
  const auto &[name, type] = list.parameters.front();
  return !name && is_void(type.type) && type.qualifiers == TypeQualifiers{};
}

} // namespace

std::expected<ParameterList, ParseError> read_parameter_list(ParserTokens &tokens, CompileContext &ctx,
                                                             ScopedSymbolTable &symbols) {
  ParameterList list;
  if (next_is(tokens, Punct::RParen)) {
    tokens.advance();
    return list;
  }
  const PrototypeScope scope(symbols);
  list.prototype = Prototype::Fixed;
  std::optional<SourceSite> void_site;
  bool more = true;
  while (more) {
    // Before C23, a parameter must precede the ellipsis.
    if (next_is(tokens, Punct::Dot3) && (!list.parameters.empty() || ctx.options().std >= CStd::C23)) {
      tokens.advance();
      list.prototype = Prototype::Variadic;
      more = false;
    } else {
      const SourceSite start = tokens.peek();
      const auto parameter = read_parameter(tokens, ctx, symbols);
      if (!parameter) return std::unexpected(parameter.error());
      if (!void_site && is_void(parameter->type.type)) void_site = start;
      list.parameters.push_back(*parameter);
      more = next_is(tokens, Punct::Comma);
      if (more) tokens.advance();
    }
  }
  if (const auto closed = read_punct(tokens, Punct::RParen, ParseErrorCode::ExpectedRightParen); !closed)
    return std::unexpected(closed.error());
  else if (is_sole_void(list)) list.parameters.clear();
  else if (void_site) return std::unexpected(ParseError{ParseErrorCode::VoidParameter, *void_site});
  return list;
}

} // namespace pepp::tc::c
