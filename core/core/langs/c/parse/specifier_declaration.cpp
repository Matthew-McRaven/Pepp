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
 *
 * Portions of this file are derived from slimcc under the MIT License.
 *
 * Copyright (c) 2019 Rui Ueyama
 * Copyright (c) 2023-2026 Hsiang-Ying Fu
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */

#include "core/langs/c/parse/specifier_declaration.hpp"
#include <algorithm>
#include <optional>
#include <span>
#include <variant>
#include <vector>
#include "core/langs/c/ast/constant_expression.hpp"
#include "core/langs/c/diagnostic.hpp"
#include "core/langs/c/lex/token_enum.hpp"
#include "core/langs/c/parse/attribute_warning.hpp"
#include "core/langs/c/parse/expression.hpp"
#include "core/langs/c/parse/gnu_attribute.hpp"
#include "core/langs/c/parse/specifier_alignment.hpp"
#include "core/langs/c/parse/specifier_builtin.hpp"
#include "core/langs/c/parse/specifier_enum.hpp"
#include "core/langs/c/parse/specifier_record.hpp"
#include "core/langs/c/parse/type_name.hpp"
#include "core/langs/c/types/bit_int.hpp"
#include "core/langs/c/types/builtin.hpp"
#include "core/langs/c/types/layout.hpp"

namespace pepp::tc::c {

namespace {

struct Specifier {
  Keyword keyword;
  SourceSite site;
};

struct BaseType {
  QualifiedType type;
  SourceSite site;
  // Unset unless a struct, union or enum specifier gives the type.
  std::optional<TagUse> tag_use = {};
  // The evaluated operand of a typeof specifier, or null.
  const Expression *typeof_operand = nullptr;
};

struct Specifiers {
  // In source order.
  std::vector<Specifier> keywords;
  // Set by a typedef name, a typeof specifier, or a struct, union or enum specifier.
  std::optional<BaseType> type;
  // Set by any type specifier.
  bool has_type = false;
  // The width of the first _BitInt. Unset if there is none.
  std::optional<Expression> bit_int_width;
  // Unset if there are no specifiers.
  SourceSite last_site;
  // In source order.
  std::vector<AlignmentSpecifier> alignments;
  // Site of the first storage-class specifier that follows a non-storage-class specifier. Unset without one.
  SourceSite misplaced_storage_site;
  // Set by the GNU attributes among the specifiers.
  EntityAttributes attributes;
};

// Returns the storage-class specifier, or None.
StorageSpecifier storage_specifier_of(Keyword keyword) {
  switch (keyword) {
  case Keyword::Extern: return StorageSpecifier::Extern;
  case Keyword::Static: return StorageSpecifier::Static;
  case Keyword::Typedef: return StorageSpecifier::Typedef;
  case Keyword::Register: return StorageSpecifier::Register;
  case Keyword::Auto: return StorageSpecifier::Auto;
  default: return StorageSpecifier::None;
  }
}

// Returns true for a storage-class specifier (C23 6.7.1p1).
bool is_storage_keyword(Keyword keyword) {
  return storage_specifier_of(keyword) != StorageSpecifier::None || keyword == Keyword::ThreadLocal ||
         keyword == Keyword::Constexpr;
}

// A keyword specifier, or the type of a typedef name.
using SpecifierValue = std::variant<Keyword, QualifiedType>;

// Consume GNU attributes into the preceding specifiers, and return the next token's specifier, if any.
std::optional<SpecifierValue> next_specifier(ParserState &parser, Specifiers &preceding) {
  preceding.attributes.merge(parse_gnu_attributes(parser.tokens, parser.ctx).entity);
  const Token &token = parser.tokens.peek();
  if (const auto keyword = specifier_keyword_at(token, parser.ctx)) return *keyword;
  // After a type specifier, an identifier is not a typedef name.
  else if (preceding.has_type) return std::nullopt;
  else if (const auto type = typedef_type_at(token, parser.symbols)) return *type;
  else return std::nullopt;
}

// '(' (<expression> | <type-name>) ')' (C23 6.7.2.5)
// Returns the type and any evaluated expression. Callers must consume the typeof keyword first.
BaseType parse_typeof_operand(ParserState &parser) {
  const Token &keyword = *parser.tokens.matched().back();
  if (starts_parenthesized_type_name(parser.tokens, parser.ctx, parser.symbols)) {
    const auto name = parse_parenthesized_type_name(parser);
    return BaseType{.type = name.type, .site = keyword, .typeof_operand = name.specifiers.typeof_operand};
  }
  const std::size_t use_count = parser.symbols.internal_function_uses().size();
  const auto operand = parse_parenthesized(parser, [&] { return parse_expression(parser); });
  // The typeof operators reject a bit-field operand (C23 6.7.2.5p3).
  if (source_bit_field(operand)) throw error_at(ParseErrorCode::SizeofTypeofBitField, keyword);
  // The type keeps its qualifiers and array type.
  BaseType base{.type = operand.type, .site = keyword};
  // C23 6.7.2.5p4 evaluates only an operand of variably modified type, and C23 6.9p3 exempts every other operand.
  if (is_variably_modified(operand.type.type)) base.typeof_operand = parser.ctx.long_arena().make<Expression>(operand);
  else parser.symbols.truncate_internal_function_uses(use_count);
  return base;
}

// Apply a deprecated attribute to the tag, and a nodiscard one to a defined type. Callers must not pass a tag
// reference.
void mark_tag(ScopedSymbolTable &symbols, const TagSpecifier &specifier, const AttributeSpecifiers &attributes) {
  const auto *record = get_as<RecordType>(specifier.type);
  const IdentID tag = record ? record->tag() : cast_as<EnumType>(specifier.type).tag();
  // GCC ignores warn_unused_result on a type.
  if (specifier.use == TagUse::Definition && attributes.contains(StandardAttribute::Nodiscard))
    symbols.set_nodiscard(specifier.type, attributes.entity.nodiscard);
  if (!tag || !attributes.entity.deprecated) return;
  auto declared = *symbols.lookup_innermost_tag(tag);
  if (!declared.deprecated) declared.deprecated = attributes.entity.deprecated;
  symbols.declare_tag(tag, declared);
}

// <struct-or-union-specifier> | <enum-specifier> (C23 6.7.2.1, 6.7.2.2)
// Returns the specifier's type and tag use. Callers must consume the keyword first.
BaseType parse_tag_specifier(ParserState &parser, Keyword keyword, const Specifiers &preceding) {
  const SourceSite site = preceding.last_site;
  auto attributes = parse_attribute_specifier_sequence(parser.tokens, parser.ctx);
  const bool has_attributes = static_cast<bool>(attributes.site);
  attributes.entity.merge(parse_gnu_attributes(parser.tokens, parser.ctx).entity);
  const DeprecatedEntityScope scope(parser, attributes.entity.deprecated);
  const auto specifier = keyword == Keyword::Enum
                             ? parse_enum_specifier(parser, site)
                             : parse_struct_or_union_specifier(parser, keyword, site, has_attributes);
  const bool is_definition = specifier.use == TagUse::Definition;
  // GNU attributes after the '}' appertain to the defined type.
  if (is_definition) attributes.entity.merge(parse_gnu_attributes(parser.tokens, parser.ctx).entity);
  // Without a definition, attributes may appear only in 'struct [[...]] S;' (C23 6.7.2.1p6).
  if (has_attributes && !is_definition) {
    if (!next_is(parser.tokens, Punct::Semi)) throw missing_syntax(ParseErrorCode::ExpectedSemicolon, parser.tokens);
    else if (!preceding.keywords.empty())
      report_diagnostic(parser.ctx, attributes.site, Severity::Warning,
                        "invalid use of attributes in empty declaration");
  }
  report_misplaced_attributes(attributes, is_definition ? AttributeSubject::TagDefinition : AttributeSubject::Tag,
                              parser.ctx);
  if (specifier.use != TagUse::Reference) mark_tag(parser.symbols, specifier, attributes);
  return BaseType{{specifier.type, {}}, site, specifier.use};
}

// <typeof-specifier> | <struct-or-union-specifier> | <enum-specifier> (C23 6.7.2)
// Return the specifier's type and its tag use, if any. Callers must consume the keyword first.
BaseType parse_typeof_or_tag_specifier(ParserState &parser, Keyword keyword, const Specifiers &preceding) {
  if (keyword == Keyword::Typeof || keyword == Keyword::TypeofUnqual) {
    auto base = parse_typeof_operand(parser);
    // typeof_unqual removes the type's qualifiers (C23 6.7.2.5p5).
    if (keyword == Keyword::TypeofUnqual) base.type = parser.ctx.types().unqualified(base.type);
    return base;
  } else {
    return parse_tag_specifier(parser, keyword, preceding);
  }
}

// Consume and return the leading specifiers.
Specifiers parse_specifiers(ParserState &parser) {
  Specifiers result;
  bool seen_non_storage = false;
  while (const auto specifier = next_specifier(parser, result)) {
    const Token &token = parser.tokens.advance();
    result.last_site = token;
    const auto *keyword = std::get_if<Keyword>(&*specifier);
    const bool is_storage = keyword && is_storage_keyword(*keyword);
    if (is_storage && seen_non_storage && !result.misplaced_storage_site) result.misplaced_storage_site = token;
    seen_non_storage = seen_non_storage || !is_storage;
    if (keyword && (*keyword == Keyword::Typeof || *keyword == Keyword::TypeofUnqual || *keyword == Keyword::Struct ||
                    *keyword == Keyword::Union || *keyword == Keyword::Enum)) {
      const auto type = parse_typeof_or_tag_specifier(parser, *keyword, result);
      if (result.type) throw ParseError{ParseErrorCode::ConflictingTypes, result.last_site};
      result.type = type;
      result.has_type = true;
    } else if (keyword) {
      result.keywords.push_back({*keyword, result.last_site});
      result.has_type = result.has_type || is_builtin_type_specifier(*keyword);
      if (*keyword == Keyword::BitInt) {
        const auto width = parse_parenthesized(parser, [&] { return parse_conditional_expression(parser); });
        if (!result.bit_int_width) result.bit_int_width = width;
      } else if (*keyword == Keyword::Alignas) result.alignments.push_back(parse_alignment_specifier(parser, token));
    } else {
      report_deprecated_use(parser, token, deprecated_attribute_of(*parser.symbols.lookup(token.ident_id())));
      result.type = BaseType{std::get<QualifiedType>(*specifier), result.last_site};
      result.has_type = true;
    }
  }
  // The attributes after the specifiers appertain to their type (C23 6.7p9).
  const bool gives_function_type = result.type && is_function(result.type->type.type);
  report_misplaced_attributes(parse_attribute_specifier_sequence(parser.tokens, parser.ctx),
                              gives_function_type ? AttributeSubject::FunctionType : AttributeSubject::OtherType,
                              parser.ctx);
  return result;
}

// Returns the 'auto' inferring the declaration's type (C23 6.7.9p1), or null. Before C23, or beside a type specifier,
// 'auto' is only a storage class.
const Specifier *find_inferring_auto(const Specifiers &specifiers, LangStandard standard) {
  if (standard < LangStandard::C23 || specifiers.has_type) return nullptr;
  const auto found = std::ranges::find(specifiers.keywords, Keyword::Auto, &Specifier::keyword);
  return found == specifiers.keywords.end() ? nullptr : &*found;
}

// Returns true if 'thread_local' or 'constexpr' may share a declaration with the other keyword (C23 6.7.1p2). Callers
// must test both argument orders.
bool pairs_with(Keyword first, Keyword second) {
  return (first == Keyword::ThreadLocal && (second == Keyword::Static || second == Keyword::Extern)) ||
         (first == Keyword::Constexpr && (second == Keyword::Register || second == Keyword::Static));
}

// Returns true if two storage-class specifiers may share a declaration (C23 6.7.1p2). An inferring 'auto' may share it
// with every storage-class specifier except 'typedef'.
bool may_combine(Keyword first, Keyword second, bool infers_type) {
  if (first == second) return false;
  else if (infers_type && (first == Keyword::Auto || second == Keyword::Auto))
    return first != Keyword::Typedef && second != Keyword::Typedef;
  else return pairs_with(first, second) || pairs_with(second, first);
}

// Returns the storage-class specifier, or None, and any 'thread_local', 'constexpr' or inferring 'auto'. Rejects a
// storage-class specifier that repeats an earlier one or may not accompany it (see may_combine).
Storage select_storage(const Specifiers &specifiers, LangStandard standard) {
  const bool infers_type = find_inferring_auto(specifiers, standard) != nullptr;
  const std::span keywords(specifiers.keywords);
  Storage storage;
  for (std::size_t i = 0; i < keywords.size(); ++i) {
    const auto &specifier = keywords[i];
    const auto keyword = specifier.keyword;
    if (!is_storage_keyword(keyword)) continue;
    const auto conflicts = [&](const Specifier &earlier) {
      return is_storage_keyword(earlier.keyword) && !may_combine(earlier.keyword, keyword, infers_type);
    };
    if (std::ranges::any_of(keywords.first(i), conflicts))
      throw ParseError{ParseErrorCode::ConflictingStorage, specifier.site};
    else if (keyword == Keyword::ThreadLocal) storage.thread_local_site = specifier.site;
    else if (keyword == Keyword::Constexpr) storage.constexpr_site = specifier.site;
    else if (keyword == Keyword::Auto && infers_type) storage.auto_site = specifier.site;
    else {
      storage.specifier = storage_specifier_of(keyword);
      storage.site = specifier.site;
    }
  }
  return storage;
}

// Returns the sites of the first 'inline' and '_Noreturn', since a repeat changes nothing (C23 6.7.4p5).
FunctionSpecifiers select_function_specifiers(std::span<const Specifier> specifiers) {
  FunctionSpecifiers result;
  for (const auto &[keyword, site] : specifiers) {
    if (keyword == Keyword::Noreturn && !result.noreturn_site) result.noreturn_site = site;
    else if (keyword == Keyword::Inline && !result.inline_site) result.inline_site = site;
  }
  return result;
}

// Evaluate the width and return the bit-precise integer type of that width, rejecting a width outside the range of
// C23 6.7.2p4.
QualifiedType select_bit_int(const Expression &width, bool is_unsigned, CompileContext &ctx) {
  const auto value = evaluate_integer_constant(width);
  if (!value) throw to_parse_error(value.error());
  else if (is_negative(*value)) throw ParseError{ParseErrorCode::BitIntTooNarrow, width.site};
  else if (const auto type = make_bit_int(value->bits, is_unsigned); !type)
    throw ParseError{type.error() == BitIntError::TooNarrow ? ParseErrorCode::BitIntTooNarrow
                                                            : ParseErrorCode::BitIntTooWide,
                     width.site};
  else return QualifiedType{ctx.builtin_types().get(*type), {}};
}

// Returns the base type and the first type specifier's site.
// Under C89 implicit int, the site is the first specifier's.
BaseType select_base_type(const Specifiers &specifiers, CompileContext &ctx) {
  const auto standard = ctx.options().std;
  BuiltinTypeSpecifiers type_specifiers;
  SourceSite first_type_site;
  for (const auto &specifier : specifiers.keywords) {
    if (!is_builtin_type_specifier(specifier.keyword)) {
      const bool is_storage = is_storage_keyword(specifier.keyword);
      const bool is_function_specifier = specifier.keyword == Keyword::Inline || specifier.keyword == Keyword::Noreturn;
      const bool is_alignment_specifier = specifier.keyword == Keyword::Alignas;
      // _Atomic is a qualifier but is unsupported, so reject it.
      const bool atomic = specifier.keyword == Keyword::Atomic;
      if (!is_storage && !is_function_specifier && !is_alignment_specifier &&
          (!is_type_qualifier(specifier.keyword) || atomic))
        throw ParseError{ParseErrorCode::UnsupportedSpecifier, specifier.site};
    }
    // A typedef name, typeof, or struct, union or enum specifier also gives the type, so report the conflict here.
    else if (specifiers.type)
      throw ParseError{ParseErrorCode::ConflictingTypes, specifier.site};
    else if (const auto added = type_specifiers.add(specifier.keyword, standard); !added)
      throw ParseError{added.error(), specifier.site};
    else if (!first_type_site) first_type_site = specifier.site;
  }
  if (specifiers.type) return *specifiers.type;
  // Return 'void' until the initializer supplies the inferred type.
  else if (const auto *inferring = find_inferring_auto(specifiers, standard))
    return BaseType{{ctx.builtin_types().get(BuiltinKind::Void), {}}, inferring->site};
  else if (type_specifiers.empty() && standard != LangStandard::C89)
    throw missing_syntax(ParseErrorCode::ExpectedType, site_after_token(specifiers.last_site));
  const auto site = first_type_site ? first_type_site : specifiers.keywords.front().site;
  if (!type_specifiers.is_bit_int()) return BaseType{{ctx.builtin_types().get(type_specifiers.kind()), {}}, site};
  return BaseType{select_bit_int(*specifiers.bit_int_width, type_specifiers.is_unsigned(), ctx), site};
}

struct Qualifiers {
  TypeQualifiers qualifiers;
  // The first qualifier.
  SourceSite first_site;
  // The first `restrict`.
  SourceSite restrict_site;
};

// Returns the specifiers' qualifiers and error sites.
Qualifiers collect_qualifiers(std::span<const Specifier> specifiers) {
  Qualifiers result;
  for (const auto &[keyword, site] : specifiers) {
    if (add_qualifier(result.qualifiers, keyword) && !result.first_site) result.first_site = site;
    if (keyword == Keyword::Restrict && !result.restrict_site) result.restrict_site = site;
  }
  return result;
}

// Callers must pass at least one specifier.
DeclarationSpecifiers resolve_specifiers(const Specifiers &specifiers, CompileContext &ctx) {
  const auto storage = select_storage(specifiers, ctx.options().std);
  const auto function_specifiers = select_function_specifiers(specifiers.keywords);
  const auto alignment = select_alignment(specifiers.alignments, ctx.layout());
  const auto base = select_base_type(specifiers, ctx);
  const auto [qualifiers, first_site, restrict_site] = collect_qualifiers(specifiers.keywords);
  // An inferred type skips the qualifier check, since only the initializer shows whether 'restrict' applies to a
  // pointer. For other types, the base type is valid, so an error comes from the qualifiers.
  if (const auto type =
          storage.auto_site ? QualifiedType{base.type.type, qualifiers} : ctx.types().qualify(base.type, qualifiers);
      type)
    return DeclarationSpecifiers{.type = *type,
                                 .storage = storage,
                                 .function_specifiers = function_specifiers,
                                 .type_site = base.site,
                                 .alignas_site = specifiers.alignments.empty() ? SourceSite{}
                                                                               : specifiers.alignments.front().keyword,
                                 .alignment = alignment,
                                 .tag_use = base.tag_use,
                                 .attributes = {.entity = specifiers.attributes},
                                 .typeof_operand = base.typeof_operand};
  else if (type.error() == TypeQualifierError::QualifiedFunction)
    throw ParseError{ParseErrorCode::QualifiedFunction, first_site};
  else throw ParseError{ParseErrorCode::RestrictedObject, restrict_site};
}

bool is_volatile_or_restrict(const TypeQualifiers &qualifiers) noexcept {
  return qualifiers.is_volatile || qualifiers.is_restrict;
}

// Returns an error for a function specifier (C23 6.7.4p2) or an enum type specifier without an enumerator list (C23
// 6.7.2.2p6), which a specifier-qualifier-list never has, or nullopt.
std::optional<ParseError> specifier_list_error(const DeclarationSpecifiers &specifiers) {
  if (const auto error = function_specifier_error(specifiers)) return error;
  else if (declares_enum_without_enumerator_list(specifiers))
    return ParseError{ParseErrorCode::EnumBaseInTypeSpecifier, specifiers.type_site};
  else return std::nullopt;
}

// Consume and return the leading specifiers, rejecting an empty list.
Specifiers parse_nonempty_specifiers(ParserState &parser) {
  auto specifiers = parse_specifiers(parser);
  if (specifiers.keywords.empty() && !specifiers.type)
    throw missing_syntax(ParseErrorCode::ExpectedSpecifier, parser.tokens.peek());
  else return specifiers;
}

} // namespace

bool is_type_qualifier(Keyword keyword) {
  switch (keyword) {
  case Keyword::Const:
  case Keyword::Volatile:
  case Keyword::Restrict:
  case Keyword::Atomic: return true;
  default: return false;
  }
}

bool add_qualifier(TypeQualifiers &qualifiers, Keyword keyword) {
  switch (keyword) {
  case Keyword::Const: qualifiers.is_const = true; return true;
  case Keyword::Volatile: qualifiers.is_volatile = true; return true;
  case Keyword::Restrict: qualifiers.is_restrict = true; return true;
  default: return false;
  }
}

std::optional<Keyword> specifier_keyword_at(const Token &token, const CompileContext &ctx) {
  const auto keyword = keyword_at(token, ctx);
  if (!keyword || token.has_flag(TokenFlag::Diagnosed) || !is_type_keyword(*keyword)) return std::nullopt;
  else return keyword;
}

std::optional<QualifiedType> typedef_type_at(const Token &token, const ScopedSymbolTable &symbols) {
  if (token.category != lex::TokenCategory::Identifier || token.has_flag(TokenFlag::Diagnosed)) return std::nullopt;
  const auto *found = std::get_if<TypedefName>(symbols.lookup(token.ident_id()));
  return found ? std::optional(found->type) : std::nullopt;
}

bool starts_specifier(const Token &token, const CompileContext &ctx, const ScopedSymbolTable &symbols) {
  return specifier_keyword_at(token, ctx) || typedef_type_at(token, symbols) ||
         keyword_at(token, ctx) == Keyword::Attribute;
}

void add_leading_attributes(DeclarationSpecifiers &specifiers, const AttributeSpecifiers &attributes) {
  const auto gnu_attributes = specifiers.attributes.entity;
  specifiers.attributes = attributes;
  specifiers.attributes.entity.merge(gnu_attributes);
}

StorageClass storage_class_of(StorageSpecifier storage) {
  if (storage == StorageSpecifier::Extern) return StorageClass::Extern;
  else if (storage == StorageSpecifier::Static) return StorageClass::Static;
  else if (storage == StorageSpecifier::Register) return StorageClass::Register;
  else return StorageClass::None;
}

StorageDuration storage_duration_of(const DeclarationSpecifiers &specifiers, const ScopedSymbolTable &symbols) {
  const auto &storage = specifiers.storage;
  // Thread storage duration (C23 6.2.4p4).
  if (storage.thread_local_site) return StorageDuration::Thread;
  // An object with linkage or 'static' has static duration (C23 6.2.4p3). File scope and 'extern' imply linkage.
  else if (symbols.at_file_scope() || storage.specifier == StorageSpecifier::Static ||
           storage.specifier == StorageSpecifier::Extern)
    return StorageDuration::Static;
  // An object with neither linkage nor 'static' has automatic storage duration (C23 6.2.4p5).
  else return StorageDuration::Automatic;
}

SourceSite storage_site_of(const DeclarationSpecifiers &specifiers) {
  const auto &storage = specifiers.storage;
  if (storage.specifier != StorageSpecifier::None) return storage.site;
  else if (storage.thread_local_site) return storage.thread_local_site;
  else if (storage.constexpr_site) return storage.constexpr_site;
  else return storage.auto_site;
}

std::optional<ParseError> function_specifier_error(const DeclarationSpecifiers &specifiers) {
  const auto &[inline_site, noreturn_site] = specifiers.function_specifiers;
  if (inline_site) return ParseError{ParseErrorCode::InlineNonFunction, inline_site};
  else if (noreturn_site) return ParseError{ParseErrorCode::NoreturnNonFunction, noreturn_site};
  else return std::nullopt;
}

std::optional<ParseError> alignment_specifier_error(const DeclarationSpecifiers &specifiers) {
  const auto site = specifiers.alignas_site;
  if (!site) return std::nullopt;
  else if (specifiers.storage.specifier == StorageSpecifier::Register)
    return ParseError{ParseErrorCode::AlignasRegister, site};
  else if (specifiers.storage.specifier == StorageSpecifier::Typedef)
    return ParseError{ParseErrorCode::AlignasWrongDeclType, site};
  else return std::nullopt;
}

std::optional<ParseError> file_scope_storage_error(const DeclarationSpecifiers &specifiers,
                                                   const ScopedSymbolTable &symbols) {
  if (!symbols.at_file_scope()) return std::nullopt;
  else if (specifiers.storage.specifier == StorageSpecifier::Register)
    return ParseError{ParseErrorCode::FileScopeRegister, specifiers.storage.site};
  else if (specifiers.storage.specifier == StorageSpecifier::Auto)
    return ParseError{ParseErrorCode::FileScopeAuto, specifiers.storage.site};
  else return std::nullopt;
}

std::optional<ParseError> thread_local_scope_error(const DeclarationSpecifiers &specifiers,
                                                   const ScopedSymbolTable &symbols) {
  const auto &storage = specifiers.storage;
  if (storage.thread_local_site && !symbols.at_file_scope() && storage.specifier == StorageSpecifier::None)
    return ParseError{ParseErrorCode::ThreadLocalNonGlobal, storage.thread_local_site};
  else return std::nullopt;
}

std::optional<ParseError> constexpr_type_error(const DeclarationSpecifiers &specifiers, QualifiedType type,
                                               SourceSite object_site) {
  if (is_function(type.type))
    return ParseError{ParseErrorCode::ConstexprNotVariable, specifiers.storage.constexpr_site};
  else if (has_qualified_element_or_member(type, is_volatile_or_restrict))
    return ParseError{ParseErrorCode::ConstexprInvalidType, object_site};
  else if (is_variably_modified(type.type)) return ParseError{ParseErrorCode::ConstexprVariablyModified, object_site};
  else return std::nullopt;
}

QualifiedType constexpr_object_type_of(QualifiedType type, CompileContext &ctx) {
  // Adding 'const' to an object type cannot fail.
  return *ctx.types().qualify(type, {.is_const = true});
}

std::optional<ParseError> underaligned_error(const DeclarationSpecifiers &specifiers, TypeRef type,
                                             const DataLayout &layout) {
  if (specifiers.alignment && specifiers.alignment < type_alignment(type, layout))
    return ParseError{ParseErrorCode::AlignasUnderaligned, specifiers.alignas_site};
  else return std::nullopt;
}

bool declares_enum_without_enumerator_list(const DeclarationSpecifiers &specifiers) {
  return get_as<EnumType>(specifiers.type.type) && specifiers.tag_use == TagUse::Declaration;
}

bool declares_or_defines_tag(const DeclarationSpecifiers &specifiers) {
  return specifiers.tag_use && *specifiers.tag_use != TagUse::Reference;
}

std::optional<ParseError> constexpr_tag_error(const DeclarationSpecifiers &specifiers) {
  if (specifiers.storage.constexpr_site && declares_or_defines_tag(specifiers))
    return ParseError{ParseErrorCode::TagInUnderspecifiedDeclaration, specifiers.type_site};
  else return std::nullopt;
}

bool defines_untagged_record(const DeclarationSpecifiers &specifiers) {
  const auto *record = get_as<RecordType>(specifiers.type.type);
  return record && !record->tag() && specifiers.tag_use == TagUse::Definition;
}

DeclarationSpecifiers parse_declaration_specifiers(ParserState &parser) {
  return resolve_specifiers(parse_nonempty_specifiers(parser), parser.ctx);
}

DeclarationSpecifiers parse_specifier_qualifier_list(ParserState &parser) {
  const auto specifiers = parse_declaration_specifiers(parser);
  // A specifier-qualifier-list has no storage class (C23 6.7.2.1p1, 6.7.7p1).
  if (const auto site = storage_site_of(specifiers)) throw ParseError{ParseErrorCode::StorageInTypeName, site};
  else if (const auto error = specifier_list_error(specifiers)) throw *error;
  else return specifiers;
}

DeclarationSpecifiers parse_compound_literal_specifiers(ParserState &parser) {
  const auto written = parse_nonempty_specifiers(parser);
  // Reject a storage-class specifier after another kind of specifier (C23 6.5.2.5p1), and 'extern', 'typedef' and
  // 'auto' anywhere (C23 6.5.2.5p5).
  const auto misplaced = std::ranges::find_if(written.keywords, [&](const Specifier &specifier) {
    return specifier.site == written.misplaced_storage_site || specifier.keyword == Keyword::Extern ||
           specifier.keyword == Keyword::Typedef || specifier.keyword == Keyword::Auto;
  });
  if (misplaced != written.keywords.end()) throw ParseError{ParseErrorCode::StorageInTypeName, misplaced->site};
  const auto specifiers = resolve_specifiers(written, parser.ctx);
  if (const auto error = specifier_list_error(specifiers)) throw *error;
  else return specifiers;
}

} // namespace pepp::tc::c
