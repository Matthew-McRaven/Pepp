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
#include "core/langs/c/context.hpp"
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

// Returns true if the type has its member or enumerator list.
bool is_defined(const TagType &type);

// <struct-or-union> <identifier> '{' <member-declaration-list> '}' (C23 6.7.2.1)
// 'enum' <identifier> [<enum-type-specifier>] '{' <enumerator-list> [','] '}' (C23 6.7.2.2)
// Define the tag's type, or check a redefinition against it, and return the specifier (C23 6.7.2.3p4, p10). Callers
// must consume the '{' first and pass the innermost scope's declaration, since a tag is in scope from its name
// (C23 6.2.1p7).
template <class ReadList, class Finish>
std::expected<TagSpecifier, ParseError> parse_tag_definition(const CompileContext &ctx, ScopedSymbolTable &symbols,
                                                             const TagDecl &declared, const Token &name,
                                                             ReadList parse_list, Finish finish) {
  const IdentID tag = name.ident_id();
  const ParseError redefinition = error_at(ParseErrorCode::Redefinition, name, declared.site);
  // Reject a tag redefined inside its own member or enumerator list (C23 6.7.2.3p1).
  if (declared.being_defined) return std::unexpected(redefinition);
  const bool was_defined = is_defined(declared.type);
  symbols.define_tag(tag, {.type = declared.type, .site = declared.site, .being_defined = true});
  const auto list = parse_list();
  symbols.define_tag(tag, declared);
  if (!list) return std::unexpected(list.error());
  // Report errors inside the list before rejecting a redefinition, which only C23 allows.
  else if (was_defined && ctx.options().std < CStd::C23) return std::unexpected(redefinition);
  else if (const auto finished = finish(*list); !finished) return std::unexpected(finished.error());
  // Point later notes at the first definition.
  else if (!was_defined) symbols.define_tag(tag, {declared.type, name});
  return TagSpecifier{std::visit([](auto *type) { return TypeRef{type}; }, declared.type), TagUse::Definition};
}

} // namespace pepp::tc::c
