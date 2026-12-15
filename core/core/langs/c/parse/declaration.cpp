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

#include <variant>
#include "core/langs/c/parse/declaration.hpp"
#include "core/langs/c/parse/declaration_specifiers.hpp"
#include "core/langs/c/parse/declarator.hpp"
#include "core/langs/c/types/builtin.hpp"

namespace pepp::tc::c {

namespace {

bool is_void(const QualifiedType &type) {
  const auto *builtin = std::get_if<const BuiltinType *>(&type.type);
  return builtin && (*builtin)->kind == BuiltinKind::Void;
}

// Do not pass Typedef, which declares no object.
StorageClass object_storage(StorageSpecifier storage) {
  if (storage == StorageSpecifier::Extern) return StorageClass::Extern;
  else if (storage == StorageSpecifier::Static) return StorageClass::Static;
  else return StorageClass::None;
}

// Declare the name unless it conflicts in the innermost scope.
std::expected<void, ParseError> declare(ScopedSymbolTable &symbols, const Token &name, const OrdinaryIdentifier &entity,
                                        CStd standard) {
  if (const auto *previous = symbols.lookup_innermost(name.ident_id())) {
    if (const auto allowed = check_redeclaration(*previous, entity, standard); !allowed)
      return std::unexpected(ParseError{.code = allowed.error(), .site = name, .name = name.text});
  }
  symbols.define(name.ident_id(), entity);
  return {};
}

SourceSite site_of(const DeclaratorOperation &operation) {
  return std::visit([](const auto &alternative) { return alternative.site; }, operation);
}

// Read one declarator and declare its identifier. Appends an object unless the declaration is a typedef.
std::expected<void, ParseError> read_init_declarator(ParserTokens &tokens, const CompileContext &ctx,
                                                     ScopedSymbolTable &symbols,
                                                     const DeclarationProperties &properties,
                                                     std::vector<ObjectDeclaration> &objects) {
  const bool is_typedef = properties.storage == StorageSpecifier::Typedef;
  const auto declarator = read_declarator(tokens, ctx);
  if (!declarator) return std::unexpected(declarator.error());
  const auto &[name, operations] = *declarator;
  // TODO: apply the operations to the base type.
  if (!operations.empty())
    return std::unexpected(ParseError{ParseErrorCode::UnsupportedDeclarator, site_of(operations.front())});
  else if (!is_typedef && is_void(properties.type))
    return std::unexpected(ParseError{ParseErrorCode::VoidObject, name});

  const auto entity =
      is_typedef ? OrdinaryIdentifier{TypedefName{properties.type}} : OrdinaryIdentifier{ObjectName{properties.type}};
  if (const auto declared = declare(symbols, name, entity, ctx.options().std); !declared) return declared;
  if (!is_typedef)
    objects.push_back(
        {name.ident_id(), properties.type, object_storage(properties.storage), properties.type_site, name});
  return {};
}

// Read comma-separated declarators, then require a semicolon.
std::expected<void, ParseError> read_declarators(ParserTokens &tokens, const CompileContext &ctx,
                                                 ScopedSymbolTable &symbols, const DeclarationProperties &properties,
                                                 std::vector<ObjectDeclaration> &objects) {
  auto result = read_init_declarator(tokens, ctx, symbols, properties, objects);
  while (result && next_is(tokens, Punct::Comma)) {
    tokens.advance();
    result = read_init_declarator(tokens, ctx, symbols, properties, objects);
  }
  if (!result) return result;
  else return read_punct(tokens, Punct::Semi, ParseErrorCode::ExpectedSemicolon);
}

} // namespace

std::expected<void, ParseError> read_declaration(ParserTokens &tokens, CompileContext &ctx, ScopedSymbolTable &symbols,
                                                 std::vector<ObjectDeclaration> &objects) {
  const auto properties = read_declaration_specifiers(tokens, ctx, symbols);
  if (!properties) return std::unexpected(properties.error());
  else return read_declarators(tokens, ctx, symbols, *properties, objects);
}

} // namespace pepp::tc::c
