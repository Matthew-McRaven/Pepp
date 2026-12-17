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
#include <functional>
#include "core/langs/c/lex/token_enum.hpp"
#include "core/langs/c/parse/parser_error.hpp"
#include "core/langs/c/parse/parser_tokens.hpp"
#include "core/langs/c/parse/scope.hpp"

namespace pepp::tc::c {

// A specifier's use of its tag. A 'struct S' with no visible tag S is a Declaration (C23 6.7.2.3p12).
enum class TagUse : u8 { Reference, Declaration, Definition };

struct TagSpecifier {
  TypeRef type;
  TagUse use;
};

// Returns Union for 'union', otherwise Struct.
StructOrUnion struct_or_union_of(Keyword keyword);

// Returns the tag's earlier declaration, searching every scope for TagUse::Reference and only the innermost scope
// for other uses. If there is none, declares the tag in the innermost scope with the caller's new type, or returns the
// caller's error. Rejects a keyword differing from the earlier declaration's (C23 6.7.2.3p1).
std::expected<TagDecl, ParseError> bind_tag(ScopedSymbolTable &symbols, TagUse use, Keyword keyword,
                                            SourceSite keyword_site, const Token &name,
                                            const std::function<std::expected<TagType, ParseError>()> &make_type);

} // namespace pepp::tc::c
