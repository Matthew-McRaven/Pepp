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
// for other uses. If there is none, declares the tag in the innermost scope with the caller's new type. Rejects a
// keyword differing from the earlier declaration's (C23 6.7.2.3p1).
TagDecl bind_tag(ScopedSymbolTable &symbols, TagUse use, Keyword keyword, SourceSite keyword_site, const Token &name,
                 const std::function<TagType()> &make_type);

// Returns true if the type has its member or enumerator list.
bool is_defined(const TagType &type);

// Marks a tag as being defined for the lifetime of this guard, then restores its declaration.
struct TagBeingDefined {
  TagBeingDefined(ScopedSymbolTable &symbols, IdentID tag, const TagDecl &declared)
      : symbols(symbols), tag(tag), declared(declared) {
    symbols.declare_tag(tag, {.type = declared.type, .site = declared.site, .being_defined = true});
  }
  ~TagBeingDefined() { symbols.declare_tag(tag, declared); }
  TagBeingDefined(const TagBeingDefined &) = delete;
  TagBeingDefined &operator=(const TagBeingDefined &) = delete;

  ScopedSymbolTable &symbols;
  IdentID tag;
  TagDecl declared;
};

// <struct-or-union> <identifier> '{' <member-declaration-list> '}' (C23 6.7.2.1)
// 'enum' <identifier> [<enum-type-specifier>] '{' <enumerator-list> [','] '}' (C23 6.7.2.2)
// Define the tag's type, or check a redefinition against it, and return the specifier (C23 6.7.2.3p4, p10). Callers
// must consume the '{' first and pass the innermost scope's declaration, since a tag is in scope from its name
// (C23 6.2.1p7).
template <class ReadList, class Finish>
TagSpecifier parse_tag_definition(const CompileContext &ctx, ScopedSymbolTable &symbols, const TagDecl &declared,
                                  const Token &name, ReadList parse_list, Finish finish) {
  const IdentID tag = name.ident_id();
  const auto redefinition = [&] { return error_at(ParseErrorCode::Redefinition, name, declared.site); };
  // Reject a tag redefined inside its own member or enumerator list (C23 6.7.2.3p1).
  if (declared.being_defined) throw redefinition();
  const bool was_defined = is_defined(declared.type);
  const auto list = [&] {
    const TagBeingDefined guard(symbols, tag, declared);
    return parse_list();
  }();
  // Report errors inside the list before rejecting a redefinition, which only C23 allows.
  if (was_defined && ctx.options().std < LangStandard::C23) throw redefinition();
  finish(list);
  // Point later notes at the first definition.
  if (!was_defined) symbols.declare_tag(tag, {.type = declared.type, .site = name, .deprecated = declared.deprecated});
  return TagSpecifier{std::visit([](auto *type) { return TypeRef{type}; }, declared.type), TagUse::Definition};
}

} // namespace pepp::tc::c
