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
#include <algorithm>
#include <functional>
#include <optional>
#include <unordered_map>
#include <vector>
#include "core/langs/c/ast/constant_expression.hpp"
#include "core/langs/c/context.hpp"
#include "core/langs/c/parse/declaration.hpp"
#include "core/langs/c/parse/declaration_static_assert.hpp"
#include "core/langs/c/parse/declarator.hpp"
#include "core/langs/c/parse/expression_conditional.hpp"
#include "core/langs/c/parse/specifier_declaration.hpp"
#include "core/langs/c/parse/type_derivation.hpp"
#include "core/langs/c/types/arithmetic.hpp"
#include "core/langs/c/types/builtin.hpp"
#include "core/langs/c/types/composite.hpp"
#include "core/langs/c/types/integer_value.hpp"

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
  // Where each name is declared, for a duplicate's note. For a name inside an anonymous member, the site is the
  // member's keyword.
  std::unordered_map<IdentID, SourceSite, pepp::handle_hash<IdentID>> sites = {};
};

// Returns an error if a member of the type cannot join the list. Only the last member of a structure may be a flexible
// array member, and a structure may not contain a type with one, though a union may (C23 6.7.2.1p3). The name is empty
// for an anonymous member.
std::expected<void, ParseError> check_flexible_array_placement(const MemberList &list, TypeRef type,
                                                               std::string_view name, SourceSite site) {
  if (list.flexible_name) return std::unexpected(error_at(ParseErrorCode::FlexibleArrayNotAtEnd, *list.flexible_name));
  else if (list.kind == TagTypeKind::Struct && has_flexible_array_member(type))
    return std::unexpected(
        ParseError{.code = ParseErrorCode::FlexibleArrayInStruct, .site = site, .quoted_text = name});
  else return {};
}

// Returns true if the list declares a name (C23 6.7.2.1p10). An anonymous member counts, since completing its record
// required one.
bool has_named_member(std::span<const Member> members) {
  return std::ranges::any_of(members, [](const Member &member) { return member.name || member.is_anonymous(); });
}

// A member declarator without its bit-field width.
struct MemberDeclarator {
  // Unset for an unnamed bit-field.
  std::optional<Token> name = {};
  QualifiedType type;
};

// [<declarator>] (C23 6.7.2.1)
// Read a declarator and return its name and derived type. If the next token is ':', consume nothing and return the base
// type.
std::expected<MemberDeclarator, ParseError> read_optional_declarator(ParserTokens &tokens, CompileContext &ctx,
                                                                     ScopedSymbolTable &symbols,
                                                                     const QualifiedType &base) {
  if (next_is(tokens, Punct::Colon)) return MemberDeclarator{.type = base};
  const auto declarator = read_declarator(tokens, ctx, symbols, DeclaratorName::Required);
  if (!declarator) return std::unexpected(declarator.error());
  const auto type = derive_type(base, declarator->operations, ctx);
  if (!type) return std::unexpected(type.error());
  else return MemberDeclarator{declarator->name, *type};
}

// Returns true for a type that C23 6.7.2.1p5 requires every implementation to accept. We reject the
// implementation-defined ones.
bool is_bit_field_type(TypeRef type) noexcept {
  return is_bool(type) || is_builtin(type, BuiltinKind::Int) || is_builtin(type, BuiltinKind::UInt) ||
         std::holds_alternative<const BitIntType *>(type);
}

// <constant-expression> (C23 6.7.2.1)
// Return a bit-field's width. Reject a bit-field type or width disallowed by C23 6.7.2.1p4 and p5. Callers must consume
// the ':' first.
std::expected<u16, ParseError> read_bit_field_width(ParserTokens &tokens, CompileContext &ctx,
                                                    ScopedSymbolTable &symbols, const MemberDeclarator &declarator,
                                                    const Token &name_or_colon) {
  const auto width = read_conditional_expression(tokens, ctx, symbols);
  if (!width) return std::unexpected(width.error());
  else if (!is_bit_field_type(declarator.type.type))
    return std::unexpected(error_at(ParseErrorCode::NotIntegralTypeBitField, name_or_colon));
  const auto value = evaluate_integer_constant(*width);
  if (!value) return std::unexpected(to_parse_error(value.error()));
  else if (is_negative(*value))
    return std::unexpected(ParseError{ParseErrorCode::BitFieldHasNegativeWidth, width->site});
  else if (value->bits > integer_traits(declarator.type.type)->width)
    return std::unexpected(ParseError{ParseErrorCode::BitFieldWidthExceedsTypeWidth, width->site});
  // A bit-field of width 0 must have no declarator (C23 6.7.2.1p4).
  else if (value->bits == 0 && declarator.name)
    return std::unexpected(ParseError{
        .code = ParseErrorCode::BitFieldHasZeroWidth, .site = width->site, .quoted_text = declarator.name->text});
  else return static_cast<u16>(value->bits);
}

// <member-declarator> ::= <declarator> | [<declarator>] ':' <constant-expression> (C23 6.7.2.1)
// Read one declarator or bit-field and append its member to the list.
std::expected<void, ParseError> read_member_declarator(ParserTokens &tokens, CompileContext &ctx,
                                                       ScopedSymbolTable &symbols, const QualifiedType &base,
                                                       MemberList &list) {
  const auto declarator = read_optional_declarator(tokens, ctx, symbols, base);
  if (!declarator) return std::unexpected(declarator.error());
  const auto &[name, type] = *declarator;
  const Token *colon = match(tokens, Punct::Colon);
  // Only a bit-field may lack a name, so an unnamed member has a ':'.
  const Token &name_or_colon = name ? *name : *colon;
  std::optional<u16> width;
  if (colon) {
    const auto bit_width = read_bit_field_width(tokens, ctx, symbols, *declarator, name_or_colon);
    if (!bit_width) return std::unexpected(bit_width.error());
    width = *bit_width;
  }
  if (is_function(type.type)) return std::unexpected(error_at(ParseErrorCode::FunctionMember, name_or_colon));
  // A member has a complete object type (C23 6.7.2.1p3). In a structure, an incomplete array is instead a flexible
  // array member.
  const bool is_flexible = list.kind == TagTypeKind::Struct && is_incomplete_array(type.type);
  if (!is_flexible && !is_complete_object(type.type))
    return std::unexpected(error_at(ParseErrorCode::IncompleteMember, name_or_colon));
  // A flexible array member must follow a named member (C23 6.7.2.1p3).
  else if (is_flexible && !has_named_member(list.members))
    return std::unexpected(error_at(ParseErrorCode::FlexibleArrayEmptyStruct, name_or_colon));
  else if (const auto placed = check_flexible_array_placement(list, type.type, name_or_colon.text, name_or_colon);
           !placed)
    return placed;

  // A record declares each member name once (C23 6.2.3p1, 6.7p3). An unnamed bit-field declares none.
  if (name) {
    if (const auto [previous, added] = list.sites.try_emplace(name->ident_id(), *name); !added)
      return std::unexpected(error_at(ParseErrorCode::DuplicateMember, *name, previous->second));
  }
  list.members.push_back({name ? name->ident_id() : IdentID{}, type, width});
  if (is_flexible) list.flexible_name = *name;
  return {};
}

// An anonymous member's names belong to the containing record (C23 6.7.2.1p15). Add each to the list, rejecting a
// duplicate.
std::expected<void, ParseError> add_member_names(const CompileContext &ctx, const RecordType &record,
                                                 SourceSite keyword_site, MemberList &list) {
  for (const auto &member : record.members()) {
    if (member.is_anonymous()) {
      const auto *inner = std::get<const RecordType *>(member.type.type);
      if (const auto added = add_member_names(ctx, *inner, keyword_site, list); !added) return added;
    } else if (!member.name) continue; // An unnamed bit-field declares no name.
    else if (const auto [previous, added] = list.sites.try_emplace(member.name, keyword_site); !added)
      return std::unexpected(ParseError{.code = ParseErrorCode::DuplicateMember,
                                        .site = keyword_site,
                                        .quoted_text = ctx.idents().text(member.name),
                                        .previous_site = previous->second});
  }
  return {};
}

// Append an anonymous member, rejecting a duplicate name or a misplaced flexible array member. Callers must pass the
// specifiers of an untagged structure or union.
std::expected<void, ParseError> add_anonymous_member(const CompileContext &ctx, const DeclarationProperties &properties,
                                                     MemberList &list) {
  const TypeRef type = properties.type.type;
  if (const auto placed = check_flexible_array_placement(list, type, {}, properties.type_site); !placed) return placed;
  else if (const auto added = add_member_names(ctx, *properties.record, properties.type_site, list); !added)
    return added;
  list.members.push_back({{}, properties.type});
  return {};
}

// <member-declaration> ::= <specifier-qualifier-list> [<member-declarator-list>] ';' | <static_assert-declaration>
//                          (C23 6.7.2.1)
// Read one member declaration and append its members, if any. Only an anonymous structure or union may omit the
// declarator list (C23 6.7.2.1p2).
std::expected<void, ParseError> read_member_declaration(ParserTokens &tokens, CompileContext &ctx,
                                                        ScopedSymbolTable &symbols, MemberList &list) {
  if (keyword_at(tokens.peek(), ctx) == Keyword::StaticAssert)
    return read_declaration_static_assert(tokens, ctx, symbols);
  const auto properties = read_specifier_qualifier_list(tokens, ctx, symbols);
  if (!properties) return std::unexpected(properties.error());
  // An untagged struct or union specifier without a declarator declares an anonymous member (C23 6.7.2.1p15).
  else if (const auto *record = properties->record; record && !record->tag() && match(tokens, Punct::Semi))
    return add_anonymous_member(ctx, *properties, list);
  else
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
  if (!has_named_member(members)) return std::unexpected(ParseError{ParseErrorCode::NoNamedMembers, keyword_site});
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
