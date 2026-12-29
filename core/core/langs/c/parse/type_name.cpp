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
#include "core/langs/c/parse/declarator.hpp"
#include "core/langs/c/parse/specifier_declaration.hpp"
#include "core/langs/c/parse/type_derivation.hpp"

namespace pepp::tc::c {

namespace {

// [<storage-class-specifiers>] <specifier-qualifier-list> [<abstract-declarator>] (C23 6.5.2.5p1, 6.7.7)
// Returns the derived type with the specifiers it was read with.
TypeName parse_type_name_with_specifiers(ParserState &parser) {
  const auto specifiers = parse_compound_literal_specifiers(parser);
  const auto declarator = parse_declarator(parser, DeclaratorName::Optional);
  // A type name's declarator is abstract (C23 6.7.7p1).
  if (declarator.name) throw error_at(ParseErrorCode::NameInTypeName, *declarator.name);
  const auto type_as_written = derive_type(specifiers.type, declarator.chunks, parser.ctx);
  return TypeName{parser.ctx.types().canonical_type(type_as_written), type_as_written, specifiers};
}

} // namespace

bool starts_type_name_after(Cursor &tokens, Punct punct, const CompileContext &ctx, const ScopedSymbolTable &symbols) {
  if (!next_is(tokens, punct)) return false;
  Cursor::Savepoint lookahead(tokens);
  tokens.advance();
  const auto &token = tokens.peek();
  const bool starts = starts_specifier(token, ctx, symbols);
  lookahead.rollback();
  return starts;
}

bool starts_parenthesized_type_name(Cursor &tokens, const CompileContext &ctx, const ScopedSymbolTable &symbols) {
  return starts_type_name_after(tokens, Punct::LParen, ctx, symbols);
}

TypeName parse_parenthesized_type_name(ParserState &parser) {
  return parse_parenthesized(parser, [&] { return parse_type_name(parser); });
}

TypeName parse_parenthesized_type_name_with_specifiers(ParserState &parser) {
  return parse_parenthesized(parser, [&] { return parse_type_name_with_specifiers(parser); });
}

std::optional<ParseError> type_name_specifier_error(const TypeName &name) {
  if (const auto site = storage_site_of(name.specifiers)) return ParseError{ParseErrorCode::StorageInTypeName, site};
  else if (name.specifiers.alignas_site)
    return ParseError{ParseErrorCode::AlignasInTypeName, name.specifiers.alignas_site};
  else return std::nullopt;
}

TypeName parse_type_name(ParserState &parser) {
  const auto name = parse_type_name_with_specifiers(parser);
  if (const auto error = type_name_specifier_error(name)) throw *error;
  else return name;
}

} // namespace pepp::tc::c
