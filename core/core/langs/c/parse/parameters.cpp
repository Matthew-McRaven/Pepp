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

#include "core/langs/c/parse/parameters.hpp"
#include "core/langs/c/lex/token_enum.hpp"
#include "core/langs/c/parse/declarator.hpp"
#include "core/langs/c/parse/specifier_declaration.hpp"
#include "core/langs/c/parse/type_derivation.hpp"

namespace pepp::tc::c {

namespace {

// Consume one parameter declaration and declare any name in the innermost scope. Returns the adjusted parameter.
std::expected<Parameter, ParseError> read_parameter(ParserTokens &tokens, CompileContext &ctx,
                                                    ScopedSymbolTable &symbols) {
  const SourceSite start = tokens.peek();
  const auto properties = read_declaration_specifiers(tokens, ctx, symbols);
  if (!properties) return std::unexpected(properties.error());
  // A parameter is an object, so it takes no function specifier (C23 6.7.4p2).
  else if (const auto error = function_specifier_error(*properties)) return std::unexpected(*error);
  // Clang rejects an alignment specifier on a parameter, which C23 6.7.5p2 does not list.
  else if (properties->alignas_site)
    return std::unexpected(ParseError{ParseErrorCode::AlignasParameter, properties->alignas_site});
  // C23 6.7.6.3p2
  else if (const auto site = properties->storage.constexpr_site ? properties->storage.constexpr_site
                                                                : properties->storage.auto_site)
    return std::unexpected(ParseError{ParseErrorCode::ParameterStorage, site});
  else if (const auto site = storage_site_of(*properties);
           site && properties->storage.specifier != StorageSpecifier::Register)
    return std::unexpected(ParseError{ParseErrorCode::ParameterStorage, site});
  const auto storage = storage_class_of(properties->storage.specifier);
  const auto declarator = read_declarator(tokens, ctx, symbols, DeclaratorName::Optional);
  if (!declarator) return std::unexpected(declarator.error());
  const auto type = derive_parameter_type(properties->type, declarator->operations, ctx);
  if (!type) return std::unexpected(type.error());
  else if (!declarator->name) return Parameter{{}, *type, start};

  const Token &name = *declarator->name;
  // Parameters have no linkage, so C23 6.7p3 forbids declaring one twice in a scope.
  if (const auto *previous = symbols.lookup_innermost(name.ident_id()))
    return std::unexpected(error_at(ParseErrorCode::DuplicateParameter, name, site_of(*previous)));
  const auto entity = ctx.next_entity_id();
  symbols.define(name.ident_id(), ObjectName{*type, name, Linkage::None, storage, entity, StorageDuration::Automatic});
  return Parameter{name.ident_id(), *type, name, entity};
}

// Returns true for a list of one unnamed, unqualified void (C23 6.7.6.3p9, J.2).
bool is_sole_void(const ParameterList &list) {
  if (list.parameters.size() != 1 || list.prototype != Prototype::Fixed) return false;
  const auto &parameter = list.parameters.front();
  return !parameter.name && is_void(parameter.type.type) && parameter.type.qualifiers == TypeQualifiers{};
}

} // namespace

std::expected<ParameterList, ParseError> read_parameter_list(ParserTokens &tokens, CompileContext &ctx,
                                                             ScopedSymbolTable &symbols) {
  ParameterList list;
  if (match(tokens, Punct::RParen)) return list;
  const ParseScope scope(symbols);
  list.prototype = Prototype::Fixed;
  SourceSite void_site;
  do {
    // Before C23, a parameter must precede the ellipsis.
    if ((!list.parameters.empty() || ctx.options().std >= CStd::C23) && match(tokens, Punct::Dot3))
      list.prototype = Prototype::Variadic;
    else {
      const SourceSite start = tokens.peek();
      const auto parameter = read_parameter(tokens, ctx, symbols);
      if (!parameter) return std::unexpected(parameter.error());
      if (!void_site && is_void(parameter->type.type)) void_site = start;
      list.parameters.push_back(*parameter);
    }
  } while (list.prototype == Prototype::Fixed && match(tokens, Punct::Comma));
  if (const auto closed = read_punct(tokens, Punct::RParen); !closed) return std::unexpected(closed.error());
  else if (is_sole_void(list)) list.parameters.clear();
  else if (void_site) return std::unexpected(ParseError{ParseErrorCode::VoidParameter, void_site});
  list.prototype_scope = symbols.copy_innermost_scope();
  return list;
}

} // namespace pepp::tc::c
