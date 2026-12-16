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
#pragma once

#include <expected>
#include "core/langs/c/parse/parser_error.hpp"
#include "core/langs/c/parse/parser_tokens.hpp"
#include "core/langs/c/parse/scope.hpp"

namespace pepp::tc::c {

struct EnumSpecifier {
  const EnumType *type;
  // Falsey unless the specifier declares a tag.
  IdentID declared_tag;
  bool has_enumerator_list;
};

// <enum-specifier> ::= 'enum' [<identifier>] [<enum-type-specifier>] '{' <enumerator-list> [','] '}'
//                    | 'enum' <identifier> [<enum-type-specifier>] (C23 6.7.2.2)
// Return the enumeration. An enumerator list declares any tag, and its enumeration constants unless it redefines an
// enumeration. Without that list, an enum type specifier declares the tag. Callers must consume the 'enum' first.
std::expected<EnumSpecifier, ParseError> read_enum_specifier(ParserTokens &tokens, CompileContext &ctx,
                                                             ScopedSymbolTable &symbols, SourceSite keyword_site);

} // namespace pepp::tc::c
