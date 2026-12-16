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
#include "core/langs/c/lex/token_enum.hpp"
#include "core/langs/c/parse/parser_error.hpp"
#include "core/langs/c/parse/parser_tokens.hpp"
#include "core/langs/c/parse/scope.hpp"

namespace pepp::tc::c {

// Returns Union for 'union', otherwise Struct.
StructOrUnion struct_or_union_of(Keyword keyword);

// Returns the caller's earlier declaration of the tag. If there is none, declares the tag in the innermost scope with a
// new type, complete only for an enumeration with a fixed underlying type. Rejects a keyword differing from the earlier
// one (C23 6.7.2.3p1).
std::expected<TagDecl, ParseError> bind_tag(CompileContext &ctx, ScopedSymbolTable &symbols, const TagDecl *previous,
                                            Keyword keyword, SourceSite keyword_site, const Token &name,
                                            const BuiltinType *fixed_underlying_type = nullptr);

} // namespace pepp::tc::c
