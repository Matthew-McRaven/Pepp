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

#include "core/langs/c/lex/token_enum.hpp"
#include "core/langs/c/parse/parser_state.hpp"
#include "core/langs/c/parse/parser_tokens.hpp"
#include "core/langs/c/parse/scope.hpp"
#include "core/langs/c/parse/tag.hpp"

namespace pepp::tc::c {

// <struct-or-union-specifier> ::=
//     <struct-or-union> [<attribute-specifier-sequence>] [<identifier>] '{' <member-declaration-list> '}'
//   | <struct-or-union> [<attribute-specifier-sequence>] <identifier> (C23 6.7.2.1)
// Return the specifier's record, declaring an unseen tag and completing the record from any member list. Without a
// member list, attributes make the specifier declare its tag even if one is visible. Callers must consume the keyword
// and any attributes first.
TagSpecifier parse_struct_or_union_specifier(ParserState &parser, Keyword keyword, SourceSite keyword_site,
                                             bool has_attributes);

// Returns true if the next tokens are 'struct' or 'union', a tag and ';'. Consumes nothing.
bool starts_forward_declaration(Tokens &tokens, const CompileContext &ctx);

// <struct-or-union> <identifier> ';' (C23 6.7.2.3)
// Read a forward declaration, declaring the tag unless the innermost scope already has it. Callers must test
// starts_forward_declaration first.
void parse_forward_declaration(ParserState &parser);

} // namespace pepp::tc::c
