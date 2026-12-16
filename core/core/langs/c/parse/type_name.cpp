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
 */
#include "core/langs/c/parse/type_name.hpp"
#include "core/langs/c/parse/declaration_specifiers.hpp"
#include "core/langs/c/parse/declarator.hpp"
#include "core/langs/c/parse/type_derivation.hpp"

namespace pepp::tc::c {

bool starts_parenthesized_type_name(ParserTokens &tokens, const CompileContext &ctx, const ScopedSymbolTable &symbols) {
  if (!next_is(tokens, Punct::LParen)) return false;
  ParserTokens::Savepoint lookahead(tokens);
  tokens.advance();
  const auto &token = tokens.peek();
  const bool starts = specifier_keyword_at(token, ctx) || typedef_type_at(token, symbols);
  lookahead.rollback();
  return starts;
}

std::expected<QualifiedType, ParseError> read_parenthesized_type_name(ParserTokens &tokens, CompileContext &ctx,
                                                                      ScopedSymbolTable &symbols) {
  tokens.advance();
  const auto type = read_type_name(tokens, ctx, symbols);
  if (!type) return type;
  else if (const auto closed = read_punct(tokens, Punct::RParen, ParseErrorCode::ExpectedRightParen); !closed)
    return std::unexpected(closed.error());
  else return type;
}

std::expected<QualifiedType, ParseError> read_type_name(ParserTokens &tokens, CompileContext &ctx,
                                                        ScopedSymbolTable &symbols) {
  const auto properties = read_declaration_specifiers(tokens, ctx, symbols);
  if (!properties) return std::unexpected(properties.error());
  // A type name takes only a specifier-qualifier-list (C23 6.7.7p1).
  else if (properties->storage != StorageSpecifier::None)
    return std::unexpected(ParseError{ParseErrorCode::StorageInTypeName, properties->storage_site});
  const auto declarator = read_declarator(tokens, ctx, symbols, DeclaratorName::Optional);
  if (!declarator) return std::unexpected(declarator.error());
  // A type name's declarator is abstract (C23 6.7.7p1).
  else if (declarator->name) return std::unexpected(error_at(ParseErrorCode::NameInTypeName, *declarator->name));
  else return derive_type(properties->type, declarator->operations, ctx);
}

} // namespace pepp::tc::c
