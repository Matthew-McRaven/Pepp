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
#include "core/langs/c/parse/specifier_record.hpp"
#include <functional>
#include <optional>
#include <unordered_map>
#include <vector>
#include "core/langs/c/context.hpp"
#include "core/langs/c/parse/declaration.hpp"
#include "core/langs/c/parse/declaration_static_assert.hpp"
#include "core/langs/c/parse/declarator.hpp"
#include "core/langs/c/parse/specifier_declaration.hpp"
#include "core/langs/c/parse/type_derivation.hpp"
#include "core/langs/c/types/composite.hpp"

namespace pepp::tc::c {

namespace {

TagTypeKind tag_type_kind(Keyword keyword) {
  return keyword == Keyword::Union ? TagTypeKind::Union : TagTypeKind::Struct;
}

// Returns the record of the earlier declaration. Without one, declares the tag in the innermost scope and returns a new
// record. Rejects a keyword differing from the earlier declaration's.
std::expected<StructOrUnionSpecifier, ParseError> bind_tag(CompileContext &ctx, ScopedSymbolTable &symbols,
                                                           const TagDecl *previous, Keyword keyword,
                                                           SourceSite keyword_site, const Token &name) {
  const IdentID tag = name.ident_id();
  const auto kind = tag_type_kind(keyword);
  // Declarations of one type must use the same keyword (C23 6.7.2.3p1).
  if (previous && previous->type->kind() != kind)
    return std::unexpected(ParseError{.code = ParseErrorCode::RedeclaredKind,
                                      .site = keyword_site,
                                      .quoted_text = name.text,
                                      .previous_site = previous->site});
  else if (previous) return StructOrUnionSpecifier{previous->type, {}};
  RecordType *type = ctx.types().make_record(kind, tag);
  symbols.define_tag(tag, {type, name});
  return StructOrUnionSpecifier{type, tag};
}

// A partly read member list.
struct MemberList {
  TagTypeKind kind;
  // The name of the flexible array member. Unset until one is read.
  std::optional<Token> flexible_name = {};
  std::vector<Member> members = {};
  // Where each member is declared, for a duplicate's note.
  std::unordered_map<IdentID, SourceSite, pepp::handle_hash<IdentID>> sites = {};
};

// <member-declarator> ::= <declarator> (C23 6.7.2.1)
// Read one declarator and append its member to the list. Bit-fields are unsupported.
std::expected<void, ParseError> read_member_declarator(ParserTokens &tokens, CompileContext &ctx,
                                                       ScopedSymbolTable &symbols, const QualifiedType &base,
                                                       MemberList &list) {
  const auto declarator = read_declarator(tokens, ctx, symbols, DeclaratorName::Required);
  if (!declarator) return std::unexpected(declarator.error());
  // Only the last member of a structure may be a flexible array member (C23 6.7.2.1p3).
  if (list.flexible_name) return std::unexpected(error_at(ParseErrorCode::FlexibleArrayNotAtEnd, *list.flexible_name));
  const Token &name = *declarator->name;
  const auto type = derive_type(base, declarator->operations, ctx);
  if (!type) return std::unexpected(type.error());
  else if (is_function(type->type)) return std::unexpected(error_at(ParseErrorCode::FunctionMember, name));
  // A member has a complete object type (C23 6.7.2.1p3). In a structure, an incomplete array is instead a flexible
  // array member.
  const bool is_flexible = list.kind == TagTypeKind::Struct && is_incomplete_array(type->type);
  if (!is_flexible && !is_complete_object(type->type))
    return std::unexpected(error_at(ParseErrorCode::IncompleteMember, name));
  // A flexible array member must follow a named member (C23 6.7.2.1p3).
  else if (is_flexible && list.members.empty())
    return std::unexpected(error_at(ParseErrorCode::FlexibleArrayEmptyStruct, name));
  // A structure may not contain a type with a flexible array member, though a union may (C23 6.7.2.1p3).
  else if (list.kind == TagTypeKind::Struct && has_flexible_array_member(type->type))
    return std::unexpected(error_at(ParseErrorCode::FlexibleArrayInStruct, name));

  // A record declares each member name once (C23 6.2.3p1, 6.7p3).
  if (const auto [previous, added] = list.sites.try_emplace(name.ident_id(), name); !added)
    return std::unexpected(error_at(ParseErrorCode::DuplicateMember, name, previous->second));
  list.members.push_back({name.ident_id(), *type});
  if (is_flexible) list.flexible_name = name;
  return {};
}

// <member-declaration> ::= <specifier-qualifier-list> [<member-declarator-list>] ';' | <static_assert-declaration>
//                          (C23 6.7.2.1)
// Read one member declaration and append its members, if any. Reject a missing declarator (C23 6.7.2.1p2), since
// anonymous structures and unions are unsupported.
std::expected<void, ParseError> read_member_declaration(ParserTokens &tokens, CompileContext &ctx,
                                                        ScopedSymbolTable &symbols, MemberList &list) {
  if (keyword_at(tokens.peek(), ctx) == Keyword::StaticAssert)
    return read_declaration_static_assert(tokens, ctx, symbols);
  const auto properties = read_specifier_qualifier_list(tokens, ctx, symbols);
  if (!properties) return std::unexpected(properties.error());
  return read_declarator_list(tokens,
                              [&] { return read_member_declarator(tokens, ctx, symbols, properties->type, list); });
}

// <member-declaration-list> ::= <member-declaration>+ (C23 6.7.2.1)
// Return the members, consuming through the '}'. Callers must consume the '{' first.
std::expected<std::vector<Member>, ParseError>
read_member_declaration_list(ParserTokens &tokens, CompileContext &ctx, ScopedSymbolTable &symbols, TagTypeKind kind) {
  MemberList list{.kind = kind};
  do {
    if (const auto member = read_member_declaration(tokens, ctx, symbols, list); !member)
      return std::unexpected(member.error());
  } while (!match(tokens, Punct::RCurly));
  return std::move(list.members);
}

// Complete the record, or return NoNamedMembers or RecordTooLarge at the keyword.
std::expected<void, ParseError> complete_record(CompileContext &ctx, RecordType &record,
                                                std::span<const Member> members, SourceSite keyword_site) {
  // A member list with no named member is undefined (C23 6.7.2.1p10).
  if (members.empty()) return std::unexpected(ParseError{ParseErrorCode::NoNamedMembers, keyword_site});
  // Every member type is complete, so completion fails only if the record is too large.
  else if (!ctx.types().complete_record(record, members))
    return std::unexpected(ParseError{ParseErrorCode::RecordTooLarge, keyword_site});
  else return {};
}

// <struct-or-union> '{' <member-declaration-list> '}' (C23 6.7.2.1)
// Return a new record of a distinct type, declaring no tag (C23 6.7.2.3p9). Callers must consume the '{' first.
std::expected<StructOrUnionSpecifier, ParseError> read_untagged_definition(ParserTokens &tokens, CompileContext &ctx,
                                                                           ScopedSymbolTable &symbols, Keyword keyword,
                                                                           SourceSite keyword_site) {
  RecordType *type = ctx.types().make_record(tag_type_kind(keyword), {});
  const auto members = read_member_declaration_list(tokens, ctx, symbols, type->kind());
  if (!members) return std::unexpected(members.error());
  else if (const auto completed = complete_record(ctx, *type, *members, keyword_site); !completed)
    return std::unexpected(completed.error());
  else return StructOrUnionSpecifier{type, {}};
}

// Returns an error unless the standard is C23 and the members correspond to the record's with the same types (C23
// 6.7.2.3p1). Callers must pass a complete record.
std::expected<void, ParseError> check_redefinition(const CompileContext &ctx, const RecordType &record,
                                                   std::span<const Member> members, const Token &name,
                                                   SourceSite previous_site) {
  if (ctx.options().std < CStd::C23)
    return std::unexpected(error_at(ParseErrorCode::Redefinition, name, previous_site));
  else if (!have_corresponding_members(record.kind(), record.members(), members, std::equal_to{}))
    return std::unexpected(error_at(ParseErrorCode::IncompatibleRedefinition, name, previous_site));
  else return {};
}

// <struct-or-union> <identifier> '{' <member-declaration-list> '}' (C23 6.7.2.1)
// Return the innermost scope's record for the tag, after the member list completes or matches it (C23 6.7.2.3p4, p10).
// Callers must consume the '{' first.
std::expected<StructOrUnionSpecifier, ParseError> read_tag_definition(ParserTokens &tokens, CompileContext &ctx,
                                                                      ScopedSymbolTable &symbols, Keyword keyword,
                                                                      SourceSite keyword_site, const Token &name) {
  const IdentID tag = name.ident_id();
  // A tag is in scope just after its name, so bind it before reading the members (C23 6.2.1p7).
  if (const auto bound = bind_tag(ctx, symbols, symbols.lookup_innermost_tag(tag), keyword, keyword_site, name); !bound)
    return std::unexpected(bound.error());
  const TagDecl declared = *symbols.lookup_innermost_tag(tag);
  // Reject a tag redefined inside its own member list (C23 6.7.2.3p1).
  if (declared.being_defined) return std::unexpected(error_at(ParseErrorCode::Redefinition, name, declared.site));
  const bool was_complete = declared.type->is_complete();
  symbols.define_tag(tag, {.type = declared.type, .site = declared.site, .being_defined = true});
  const auto members = read_member_declaration_list(tokens, ctx, symbols, declared.type->kind());
  symbols.define_tag(tag, declared);
  if (!members) return std::unexpected(members.error());
  const auto defined = was_complete ? check_redefinition(ctx, *declared.type, *members, name, declared.site)
                                    : complete_record(ctx, *declared.type, *members, keyword_site);
  if (!defined) return std::unexpected(defined.error());
  // Point later notes at the first definition.
  else if (!was_complete) symbols.define_tag(tag, {declared.type, name});
  return StructOrUnionSpecifier{declared.type, tag};
}

} // namespace

std::expected<StructOrUnionSpecifier, ParseError>
read_struct_or_union_specifier(ParserTokens &tokens, CompileContext &ctx, ScopedSymbolTable &symbols, Keyword keyword,
                               SourceSite keyword_site) {
  if (match(tokens, Punct::LCurly)) return read_untagged_definition(tokens, ctx, symbols, keyword, keyword_site);
  const auto name = read_name(tokens, ctx);
  if (!name) return std::unexpected(name.error());
  else if (match(tokens, Punct::LCurly)) return read_tag_definition(tokens, ctx, symbols, keyword, keyword_site, *name);

  // Reuse the visible tag, or declare one if there is none (C23 6.7.2.3p12, p13).
  return bind_tag(ctx, symbols, symbols.lookup_tag(name->ident_id()), keyword, keyword_site, *name);
}

bool starts_forward_declaration(ParserTokens &tokens, const CompileContext &ctx) {
  const auto keyword = specifier_keyword_at(tokens.peek(), ctx);
  if (keyword != Keyword::Struct && keyword != Keyword::Union) return false;
  ParserTokens::Savepoint lookahead(tokens);
  tokens.advance();
  const bool starts = read_name(tokens, ctx) && next_is(tokens, Punct::Semi);
  lookahead.rollback();
  return starts;
}

std::expected<void, ParseError> read_forward_declaration(ParserTokens &tokens, CompileContext &ctx,
                                                         ScopedSymbolTable &symbols) {
  const Token &keyword_token = tokens.advance();
  const Token &name = tokens.advance();
  // A forward declaration hides a tag of an outer scope (C23 6.7.2.3p11).
  const TagDecl *previous = symbols.lookup_innermost_tag(name.ident_id());
  const auto specifier = bind_tag(ctx, symbols, previous, *keyword_at(keyword_token, ctx), keyword_token, name);
  // On error, leave the ';' for recovery.
  if (!specifier) return std::unexpected(specifier.error());
  tokens.advance();
  return {};
}

} // namespace pepp::tc::c
