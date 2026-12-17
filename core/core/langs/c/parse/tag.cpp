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

namespace pepp::tc::c {

namespace {

// Returns the keyword that declares the type.
Keyword tag_keyword(const TagType &type) {
  if (const auto *record = std::get_if<RecordType *>(&type))
    return (*record)->kind() == StructOrUnion::Union ? Keyword::Union : Keyword::Struct;
  else return Keyword::Enum;
}

} // namespace

bool is_defined(const TagType &type) {
  if (const auto *record = std::get_if<RecordType *>(&type)) return (*record)->is_complete();
  else return std::get<EnumType *>(type)->is_defined();
}

StructOrUnion struct_or_union_of(Keyword keyword) {
  return keyword == Keyword::Union ? StructOrUnion::Union : StructOrUnion::Struct;
}

std::expected<TagDecl, ParseError> bind_tag(ScopedSymbolTable &symbols, TagUse use, Keyword keyword,
                                            SourceSite keyword_site, const Token &name,
                                            const std::function<std::expected<TagType, ParseError>()> &make_type) {
  const IdentID tag = name.ident_id();
  const TagDecl *previous = use == TagUse::Reference ? symbols.lookup_tag(tag) : symbols.lookup_innermost_tag(tag);
  // Declarations of one type must use the same keyword (C23 6.7.2.3p1).
  if (previous && tag_keyword(previous->type) != keyword)
    return std::unexpected(ParseError{.code = ParseErrorCode::RedeclaredKind,
                                      .site = keyword_site,
                                      .quoted_text = name.text,
                                      .previous_site = previous->site});
  else if (previous) return *previous;
  const auto type = make_type();
  if (!type) return std::unexpected(type.error());
  const TagDecl declared{*type, name};
  symbols.define_tag(tag, declared);
  return declared;
}

} // namespace pepp::tc::c
