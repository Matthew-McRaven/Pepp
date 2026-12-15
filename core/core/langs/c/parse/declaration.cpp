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
#include "core/langs/c/lex/token_enum.hpp"
#include "core/langs/c/parse/declaration.hpp"
#include "core/langs/c/parse/declaration_specifiers.hpp"
#include "core/langs/c/types/builtin.hpp"

namespace pepp::tc::c {

namespace {

// Read a non-keyword identifier. At EOF, place the error after the preceding token.
std::expected<Token, ParseError> read_name(ParserTokens &tokens, const CompileContext &ctx, SourceSite preceding_site) {
  const auto &token = tokens.peek();
  if (token.category != lex::TokenCategory::Ident || token.has_flag(CTokenFlag::Diagnosed) || keyword_at(token, ctx)) {
    const auto site = token.is_eof() ? site_after_token(preceding_site) : SourceSite{token};
    return std::unexpected(
        ParseError{.code = ParseErrorCode::ExpectedName, .site = site, .prefer_token_diagnostic = true});
  }
  tokens.advance();
  return token;
}

// Returns true if the next token is the given punctuator and has no preprocessing diagnostic.
bool next_is(ParserTokens &tokens, Punct punct) {
  const auto &token = tokens.peek();
  return token.is_punct(punct) && !token.has_flag(CTokenFlag::Diagnosed);
}

// If the semicolon is missing, leave the next token for recovery.
std::expected<void, ParseError> read_semicolon(ParserTokens &tokens, SourceSite name_site) {
  if (!next_is(tokens, Punct::Semi))
    return std::unexpected(ParseError{.code = ParseErrorCode::ExpectedSemicolon,
                                      .site = site_after_token(name_site),
                                      .prefer_token_diagnostic = true});
  tokens.advance();
  return {};
}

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

// Read and declare one declarator, and return its identifier's site. Appends an object unless the declaration is a
// typedef.
std::expected<SourceSite, ParseError> read_declarator(ParserTokens &tokens, const CompileContext &ctx,
                                                      ScopedSymbolTable &symbols,
                                                      const DeclarationProperties &properties,
                                                      SourceSite preceding_site,
                                                      std::vector<ObjectDeclaration> &objects) {
  const bool is_typedef = properties.storage == StorageSpecifier::Typedef;
  const auto name = read_name(tokens, ctx, preceding_site);
  if (!name) return std::unexpected(name.error());
  else if (!is_typedef && is_void(properties.type))
    return std::unexpected(ParseError{ParseErrorCode::VoidObject, *name});

  const auto entity =
      is_typedef ? OrdinaryIdentifier{TypedefName{properties.type}} : OrdinaryIdentifier{ObjectName{properties.type}};
  if (const auto declared = declare(symbols, *name, entity, ctx.options().std); !declared)
    return std::unexpected(declared.error());
  if (!is_typedef)
    objects.push_back(
        {name->ident_id(), properties.type, object_storage(properties.storage), properties.type_site, *name});
  return SourceSite{*name};
}

// Read comma-separated declarators, then require a semicolon.
std::expected<void, ParseError> read_declarators(ParserTokens &tokens, const CompileContext &ctx,
                                                 ScopedSymbolTable &symbols, const DeclarationProperties &properties,
                                                 std::vector<ObjectDeclaration> &objects) {
  auto name_site = read_declarator(tokens, ctx, symbols, properties, properties.last_specifier_site, objects);
  while (name_site && next_is(tokens, Punct::Comma)) {
    const SourceSite comma_site = tokens.advance();
    name_site = read_declarator(tokens, ctx, symbols, properties, comma_site, objects);
  }
  if (!name_site) return std::unexpected(name_site.error());
  else return read_semicolon(tokens, *name_site);
}

} // namespace

std::expected<void, ParseError> read_declaration(ParserTokens &tokens, CompileContext &ctx, ScopedSymbolTable &symbols,
                                                 std::vector<ObjectDeclaration> &objects) {
  const auto properties = read_declaration_specifiers(tokens, ctx, symbols);
  if (!properties) return std::unexpected(properties.error());
  else return read_declarators(tokens, ctx, symbols, *properties, objects);
}

} // namespace pepp::tc::c
