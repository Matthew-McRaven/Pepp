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

#include "core/langs/c/parse/attribute_specifier.hpp"
#include "core/langs/c/parse/parser_tokens.hpp"

namespace pepp::tc::c {

// <gnu-attributes> ::= <gnu-attribute>*
// <gnu-attribute> ::= '__attribute__' '(' '(' <gnu-attrib> (',' <gnu-attrib>)* ')' ')'
// Returns the site of the first '__attribute__', and any deprecated, fallthrough and warn_unused_result attributes.
// Reports an unsupported attribute as an error and an unknown one as a warning.
AttributeSpecifiers parse_gnu_attributes(Cursor &tokens, CompileContext &ctx);

// Returns true if the attribute is known, and reports an error for an unsupported one.
bool check_gnu_attribute(const Token &word, CompileContext &ctx);

// ['(' [<string-literal>+] ')']
// Adds a deprecated, fallthrough or warn_unused_result attribute to those read so far, consuming only the clause of
// deprecated. Callers must consume the attribute's name first.
void parse_gnu_attribute_argument_clause(Cursor &tokens, CompileContext &ctx, const Token &word,
                                         AttributeSpecifiers &attributes);

// <string-literal>+ (C23 6.4.5)
// Returns the joined value without its terminating zero, or an empty text for wide characters.
std::string_view parse_attribute_message(Cursor &tokens, CompileContext &ctx);

} // namespace pepp::tc::c
