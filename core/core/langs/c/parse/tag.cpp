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
#include "core/langs/c/parse/tag.hpp"
#include "core/langs/c/context.hpp"

namespace pepp::tc::c {

namespace {

// Returns the keyword that declares the type.
Keyword tag_keyword(const TagType &type) {
  if (const auto *record = std::get_if<RecordType *>(&type))
    return (*record)->kind() == StructOrUnion::Union ? Keyword::Union : Keyword::Struct;
  else return Keyword::Enum;
}

// Returns a new enumeration for 'enum' or a new record otherwise. Only an enumeration with a fixed underlying type
// starts complete.
TagType make_tag_type(CompileContext &ctx, Keyword keyword, IdentID tag, const BuiltinType *fixed_underlying_type) {
  if (keyword == Keyword::Enum) return ctx.types().make_enum(tag, fixed_underlying_type);
  else return ctx.types().make_record(struct_or_union_of(keyword), tag);
}

} // namespace

StructOrUnion struct_or_union_of(Keyword keyword) {
  return keyword == Keyword::Union ? StructOrUnion::Union : StructOrUnion::Struct;
}

std::expected<TagDecl, ParseError> bind_tag(CompileContext &ctx, ScopedSymbolTable &symbols, const TagDecl *previous,
                                            Keyword keyword, SourceSite keyword_site, const Token &name,
                                            const BuiltinType *fixed_underlying_type) {
  // Declarations of one type must use the same keyword (C23 6.7.2.3p1).
  if (previous && tag_keyword(previous->type) != keyword)
    return std::unexpected(ParseError{.code = ParseErrorCode::RedeclaredKind,
                                      .site = keyword_site,
                                      .quoted_text = name.text,
                                      .previous_site = previous->site});
  else if (previous) return *previous;
  const IdentID tag = name.ident_id();
  const TagDecl declared{make_tag_type(ctx, keyword, tag, fixed_underlying_type), name};
  symbols.define_tag(tag, declared);
  return declared;
}

} // namespace pepp::tc::c
