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

// A partly read member list.
struct MemberList {
  StructOrUnion kind;
  // The name of the flexible array member. Unset until one is read.
  std::optional<Token> flexible_name = {};
  std::vector<Member> members = {};
  // Where each name is declared, for a duplicate's note. For a name inside an anonymous member, the site is the
  // member's keyword.
  std::unordered_map<IdentID, SourceSite, pepp::handle_hash<IdentID>> sites = {};
};

// Add a member's names to the list, rejecting a duplicate (C23 6.2.3p1, 6.7p3). An anonymous member's names belong to
// the containing record (C23 6.7.2.1p15), and an unnamed bit-field declares none. A duplicate's error quotes the given
// text, or the identifier if that text is empty.
std::expected<void, ParseError> add_member_names(const CompileContext &ctx, MemberList &list, const Member &member,
                                                 SourceSite site, std::string_view quoted_text = {}) {
  if (member.is_anonymous()) {
    for (const auto &inner : std::get<const RecordType *>(member.type.type)->members())
      if (const auto added = add_member_names(ctx, list, inner, site); !added) return added;
  } else if (member.name) {
    if (const auto [previous, added] = list.sites.try_emplace(member.name, site); !added)
      return std::unexpected(
          ParseError{.code = ParseErrorCode::DuplicateMember,
                     .site = site,
                     .quoted_text = quoted_text.empty() ? ctx.idents().text(member.name) : quoted_text,
                     .previous_site = previous->second});
  }
  return {};
}

// Append a member and declare its names, rejecting a duplicate name or a misplaced flexible array member. Only the last
// member of a structure may be a flexible array member. A union may contain a type with a flexible array member, but a
// structure may not (C23 6.7.2.1p3). For an anonymous member, pass no quoted text.
std::expected<void, ParseError> add_member(const CompileContext &ctx, MemberList &list, const Member &member,
                                           SourceSite site, std::string_view quoted_text = {}) {
  if (list.flexible_name) return std::unexpected(error_at(ParseErrorCode::FlexibleArrayNotAtEnd, *list.flexible_name));
  else if (list.kind == StructOrUnion::Struct && has_flexible_array_member(member.type.type))
    return std::unexpected(
        ParseError{.code = ParseErrorCode::FlexibleArrayInStruct, .site = site, .quoted_text = quoted_text});
  else if (const auto added = add_member_names(ctx, list, member, site, quoted_text); !added) return added;
  list.members.push_back(member);
  return {};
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
// implementation-defined types, such as enumerations.
bool is_bit_field_type(TypeRef type) noexcept {
  return is_builtin(type, BuiltinKind::Bool) || is_builtin(type, BuiltinKind::Int) ||
         is_builtin(type, BuiltinKind::UInt) || std::holds_alternative<const BitIntType *>(type);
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
                                                       ScopedSymbolTable &symbols,
                                                       const DeclarationProperties &properties, MemberList &list) {
  const auto declarator = read_optional_declarator(tokens, ctx, symbols, properties.type);
  if (!declarator) return std::unexpected(declarator.error());
  const auto &[name, type] = *declarator;
  const Token *colon = match(tokens, Punct::Colon);
  // Only a bit-field may lack a name, so an unnamed member has a ':'.
  const Token &name_or_colon = name ? *name : *colon;
  std::optional<u16> width;
  // C23 6.7.5p2 forbids an alignment specifier on a bit-field.
  if (colon && properties.alignas_site)
    return std::unexpected(ParseError{ParseErrorCode::AlignasBitField, properties.alignas_site});
  else if (colon) {
    const auto bit_width = read_bit_field_width(tokens, ctx, symbols, *declarator, name_or_colon);
    if (!bit_width) return std::unexpected(bit_width.error());
    width = *bit_width;
  }
  if (is_function(type.type)) return std::unexpected(error_at(ParseErrorCode::FunctionMember, name_or_colon));
  // A member has a complete object type (C23 6.7.2.1p3). In a structure, an incomplete array is instead a flexible
  // array member.
  const bool is_flexible = list.kind == StructOrUnion::Struct && is_incomplete_array(type.type);
  if (!is_flexible && !is_complete_object(type.type))
    return std::unexpected(error_at(ParseErrorCode::IncompleteMember, name_or_colon));
  // A flexible array member must follow a named member (C23 6.7.2.1p3).
  else if (is_flexible && !has_named_member(list.members))
    return std::unexpected(error_at(ParseErrorCode::FlexibleArrayEmptyStruct, name_or_colon));
  else if (const auto error = underaligned_error(properties, type.type, ctx.layout())) return std::unexpected(*error);
  else if (const auto added = add_member(ctx, list,
                                         {.name = name ? name->ident_id() : IdentID{},
                                          .type = type,
                                          .width = width,
                                          .alignment = properties.alignment},
                                         name_or_colon, name_or_colon.text);
           !added)
    return added;
  if (is_flexible) list.flexible_name = *name;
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
  else if (defines_untagged_record(*properties) && match(tokens, Punct::Semi)) {
    if (const auto error = underaligned_error(*properties, properties->type.type, ctx.layout()))
      return std::unexpected(*error);
    else
      return add_member(ctx, list, {.type = properties->type, .alignment = properties->alignment},
                        properties->type_site);
  } else
    return read_declarator_list(tokens,
                                [&] { return read_member_declarator(tokens, ctx, symbols, *properties, list); });
}

// <member-declaration-list> ::= <member-declaration>+ (C23 6.7.2.1)
// Return the members, consuming through the '}'. Callers must consume the '{' first.
std::expected<std::vector<Member>, ParseError> read_member_declaration_list(ParserTokens &tokens, CompileContext &ctx,
                                                                            ScopedSymbolTable &symbols,
                                                                            StructOrUnion kind) {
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
std::expected<TagSpecifier, ParseError> read_untagged_definition(ParserTokens &tokens, CompileContext &ctx,
                                                                 ScopedSymbolTable &symbols, Keyword keyword,
                                                                 SourceSite keyword_site) {
  RecordType *type = ctx.types().make_record(struct_or_union_of(keyword), {});
  const auto members = read_member_declaration_list(tokens, ctx, symbols, type->kind());
  if (!members) return std::unexpected(members.error());
  else if (const auto completed = complete_record(ctx, *type, *members, keyword_site); !completed)
    return std::unexpected(completed.error());
  else return TagSpecifier{type, TagUse::Definition};
}

// Returns an error unless the members correspond to the record's with the same types (C23 6.7.2.3p1). Callers must pass
// a complete record.
std::expected<void, ParseError> check_redefinition(const RecordType &record, std::span<const Member> members,
                                                   const Token &name, SourceSite previous_site) {
  if (!have_corresponding_members(record.kind(), record.members(), members, std::equal_to{}))
    return std::unexpected(error_at(ParseErrorCode::IncompatibleRedefinition, name, previous_site));
  else return {};
}

// Returns the tag's declaration from bind_tag, whose new type is an incomplete record.
std::expected<TagDecl, ParseError> bind_record_tag(CompileContext &ctx, ScopedSymbolTable &symbols, TagUse use,
                                                   Keyword keyword, SourceSite keyword_site, const Token &name) {
  return bind_tag(symbols, use, keyword, keyword_site, name,
                  [&] { return ctx.types().make_record(struct_or_union_of(keyword), name.ident_id()); });
}

} // namespace

std::expected<TagSpecifier, ParseError> read_struct_or_union_specifier(ParserTokens &tokens, CompileContext &ctx,
                                                                       ScopedSymbolTable &symbols, Keyword keyword,
                                                                       SourceSite keyword_site) {
  if (match(tokens, Punct::LCurly)) return read_untagged_definition(tokens, ctx, symbols, keyword, keyword_site);
  const auto name = read_name(tokens, ctx);
  if (!name) return std::unexpected(name.error());
  // A specifier without a member list declares a tag only if none is visible (C23 6.7.2.3p12, p13).
  const bool has_member_list = match(tokens, Punct::LCurly);
  const auto use = has_member_list                        ? TagUse::Definition
                   : symbols.lookup_tag(name->ident_id()) ? TagUse::Reference
                                                          : TagUse::Declaration;
  const auto declared = bind_record_tag(ctx, symbols, use, keyword, keyword_site, *name);
  if (!declared) return std::unexpected(declared.error());
  RecordType *const record = std::get<RecordType *>(declared->type);
  if (!has_member_list) return TagSpecifier{record, use};
  else
    return read_tag_definition(
        ctx, symbols, *declared, *name,
        [&] { return read_member_declaration_list(tokens, ctx, symbols, record->kind()); },
        [&](std::span<const Member> members) {
          return record->is_complete() ? check_redefinition(*record, members, *name, declared->site)
                                       : complete_record(ctx, *record, members, keyword_site);
        });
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
  const auto declared =
      bind_record_tag(ctx, symbols, TagUse::Declaration, *keyword_at(keyword_token, ctx), keyword_token, name);
  // On error, leave the ';' for recovery.
  if (!declared) return std::unexpected(declared.error());
  tokens.advance();
  return {};
}

} // namespace pepp::tc::c
