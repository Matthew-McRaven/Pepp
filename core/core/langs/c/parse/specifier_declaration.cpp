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
#include "core/langs/c/lex/token_enum.hpp"
#include "core/langs/c/parse/expression_comma.hpp"
#include "core/langs/c/parse/expression_conditional.hpp"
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

// Returns the token's specifier, if any. After a type specifier, an identifier is not a typedef name.
std::optional<SpecifierValue> specifier_at(const Token &token, const CompileContext &ctx,
                                           const ScopedSymbolTable &symbols, bool follows_type) {
  if (const auto keyword = specifier_keyword_at(token, ctx)) return *keyword;
  else if (follows_type) return std::nullopt;
  else if (const auto type = typedef_type_at(token, symbols)) return *type;
  else return std::nullopt;
}

// Consume the parenthesized type name or expression after a typeof operator and return its type (C23 6.7.2.5p4). An
// expression operand keeps its qualifiers and array type. Callers must consume the keyword first.
std::expected<QualifiedType, ParseError> read_typeof_operand(ParserTokens &tokens, CompileContext &ctx,
                                                             ScopedSymbolTable &symbols) {
  const Token &keyword = *tokens.matched().back();
  if (starts_parenthesized_type_name(tokens, ctx, symbols)) return read_parenthesized_type_name(tokens, ctx, symbols);
  else if (const auto operand = read_parenthesized(tokens, [&] { return read_comma_expression(tokens, ctx, symbols); });
           !operand)
    return std::unexpected(operand.error());
  // The typeof operators reject a bit-field operand (C23 6.7.2.5p3).
  else if (source_bit_field(*operand)) return std::unexpected(error_at(ParseErrorCode::SizeofTypeofBitField, keyword));
  else return operand->type;
}

// <typeof-specifier> | <struct-or-union-specifier> | <enum-specifier> (C23 6.7.2)
// Return the specifier's type and its tag use, if any. Callers must consume the keyword first.
std::expected<BaseType, ParseError> read_typeof_or_tag_specifier(ParserTokens &tokens, CompileContext &ctx,
                                                                 ScopedSymbolTable &symbols, Keyword keyword,
                                                                 SourceSite site) {
  if (keyword == Keyword::Typeof || keyword == Keyword::TypeofUnqual) {
    const auto operand = read_typeof_operand(tokens, ctx, symbols);
    if (!operand) return std::unexpected(operand.error());
    else if (keyword == Keyword::Typeof) return BaseType{*operand, site};
    // typeof_unqual removes the type's qualifiers (C23 6.7.2.5p5).
    else return BaseType{ctx.types().unqualified(*operand), site};
  } else {
    const auto specifier = keyword == Keyword::Enum
                               ? read_enum_specifier(tokens, ctx, symbols, site)
                               : read_struct_or_union_specifier(tokens, ctx, symbols, keyword, site);
    if (!specifier) return std::unexpected(specifier.error());
    else return BaseType{{specifier->type, {}}, site, specifier->use};
  }
}

// Consume and return the leading specifiers.
std::expected<Specifiers, ParseError> read_specifiers(ParserTokens &tokens, CompileContext &ctx,
                                                      ScopedSymbolTable &symbols) {
  Specifiers result;
  bool seen_non_storage = false;
  while (const auto specifier = specifier_at(tokens.peek(), ctx, symbols, result.has_type)) {
    const Token &token = tokens.advance();
    result.last_site = token;
    const auto *keyword = std::get_if<Keyword>(&*specifier);
    const bool is_storage = keyword && is_storage_keyword(*keyword);
    if (is_storage && seen_non_storage && !result.misplaced_storage_site) result.misplaced_storage_site = token;
    seen_non_storage = seen_non_storage || !is_storage;
    if (keyword && (*keyword == Keyword::Typeof || *keyword == Keyword::TypeofUnqual || *keyword == Keyword::Struct ||
                    *keyword == Keyword::Union || *keyword == Keyword::Enum)) {
      const auto type = read_typeof_or_tag_specifier(tokens, ctx, symbols, *keyword, result.last_site);
      if (!type) return std::unexpected(type.error());
      else if (result.type) return std::unexpected(ParseError{ParseErrorCode::ConflictingTypes, result.last_site});
      result.type = *type;
      result.has_type = true;
    } else if (keyword) {
      result.keywords.push_back({*keyword, result.last_site});
      result.has_type = result.has_type || is_builtin_type_specifier(*keyword);
      if (*keyword == Keyword::BitInt) {
        const auto width =
            read_parenthesized(tokens, [&] { return read_conditional_expression(tokens, ctx, symbols); });
        if (!width) return std::unexpected(width.error());
        else if (!result.bit_int_width) result.bit_int_width = *width;
      } else if (*keyword == Keyword::Alignas) {
        const auto alignment_specifier = read_alignment_specifier(tokens, ctx, symbols, token);
        if (!alignment_specifier) return std::unexpected(alignment_specifier.error());
        else result.alignments.push_back(*alignment_specifier);
      }
    } else {
      result.type = BaseType{std::get<QualifiedType>(*specifier), result.last_site};
      result.has_type = true;
    }
  }
  return result;
}

// Returns the 'auto' inferring the declaration's type (C23 6.7.9p1), or null. Before C23, or beside a type specifier,
// 'auto' is only a storage class.
const Specifier *find_inferring_auto(const Specifiers &specifiers, CStd standard) {
  if (standard < CStd::C23 || specifiers.has_type) return nullptr;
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
std::expected<Storage, ParseError> select_storage(const Specifiers &specifiers, CStd standard) {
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
      return std::unexpected(ParseError{ParseErrorCode::ConflictingStorage, specifier.site});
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
std::expected<QualifiedType, ParseError> select_bit_int(const Expression &width, bool is_unsigned,
                                                        CompileContext &ctx) {
  const auto value = evaluate_integer_constant(width);
  if (!value) return std::unexpected(to_parse_error(value.error()));
  else if (is_negative(*value)) return std::unexpected(ParseError{ParseErrorCode::BitIntWidthTooSmall, width.site});
  else if (const auto type = make_bit_int(value->bits, is_unsigned); !type)
    return std::unexpected(ParseError{type.error() == BitIntError::TooNarrow ? ParseErrorCode::BitIntWidthTooSmall
                                                                             : ParseErrorCode::BitIntWidthTooLarge,
                                      width.site});
  else return QualifiedType{ctx.builtin_types().get(*type), {}};
}

// Returns the base type and the first type specifier's site.
// Under C89 implicit int, the site is the first specifier's.
std::expected<BaseType, ParseError> select_base_type(const Specifiers &specifiers, CompileContext &ctx) {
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
        return std::unexpected(ParseError{ParseErrorCode::UnsupportedSpecifier, specifier.site});
    }
    // A typedef name, typeof, or struct, union or enum specifier also gives the type, so report the conflict here.
    else if (specifiers.type)
      return std::unexpected(ParseError{ParseErrorCode::ConflictingTypes, specifier.site});
    else if (const auto added = type_specifiers.add(specifier.keyword, standard); !added)
      return std::unexpected(ParseError{added.error(), specifier.site});
    else if (!first_type_site) first_type_site = specifier.site;
  }
  if (specifiers.type) return *specifiers.type;
  // Return 'void' until the initializer supplies the inferred type.
  else if (const auto *inferring = find_inferring_auto(specifiers, standard))
    return BaseType{{ctx.builtin_types().get(BuiltinKind::Void), {}}, inferring->site};
  else if (type_specifiers.empty() && standard != CStd::C89)
    return std::unexpected(ParseError{.code = ParseErrorCode::ExpectedType,
                                      .site = site_after_token(specifiers.last_site),
                                      .prefer_token_diagnostic = true});
  const auto site = first_type_site ? first_type_site : specifiers.keywords.front().site;
  if (!type_specifiers.is_bit_int()) return BaseType{{ctx.builtin_types().get(type_specifiers.kind()), {}}, site};
  else if (const auto bit_int = select_bit_int(*specifiers.bit_int_width, type_specifiers.is_unsigned(), ctx); !bit_int)
    return std::unexpected(bit_int.error());
  else return BaseType{*bit_int, site};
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

// Returns the declaration's properties. Requires at least one specifier.
std::expected<DeclarationProperties, ParseError> resolve_specifiers(const Specifiers &specifiers, CompileContext &ctx) {
  const auto storage = select_storage(specifiers, ctx.options().std);
  if (!storage) return std::unexpected(storage.error());
  const auto function_specifiers = select_function_specifiers(specifiers.keywords);
  const auto alignment = select_alignment(specifiers.alignments, ctx.layout());
  if (!alignment) return std::unexpected(alignment.error());
  const auto base = select_base_type(specifiers, ctx);
  if (!base) return std::unexpected(base.error());
  const auto [qualifiers, first_site, restrict_site] = collect_qualifiers(specifiers.keywords);
  // An inferred type skips the qualifier check, since only the initializer shows whether 'restrict' applies to a
  // pointer. For other types, the base type is valid, so an error comes from the qualifiers.
  if (const auto type =
          storage->auto_site ? QualifiedType{base->type.type, qualifiers} : ctx.types().qualify(base->type, qualifiers);
      type)
    return DeclarationProperties{.type = *type,
                                 .storage = *storage,
                                 .function_specifiers = function_specifiers,
                                 .type_site = base->site,
                                 .alignas_site = specifiers.alignments.empty() ? SourceSite{}
                                                                               : specifiers.alignments.front().keyword,
                                 .alignment = *alignment,
                                 .tag_use = base->tag_use};
  else if (type.error() == TypeQualifierError::QualifiedFunction)
    return std::unexpected(ParseError{ParseErrorCode::QualifiedFunction, first_site});
  else return std::unexpected(ParseError{ParseErrorCode::RestrictedObject, restrict_site});
}

bool is_volatile_or_restrict(const TypeQualifiers &qualifiers) noexcept {
  return qualifiers.is_volatile || qualifiers.is_restrict;
}

// Returns an error for a function specifier (C23 6.7.4p2) or an enum type specifier without an enumerator list (C23
// 6.7.2.2p6), which a specifier-qualifier-list never has, or nullopt.
std::optional<ParseError> specifier_list_error(const DeclarationProperties &properties) {
  if (const auto error = function_specifier_error(properties)) return error;
  else if (declares_enum_without_enumerator_list(properties))
    return ParseError{ParseErrorCode::EnumBaseInTypeSpecifier, properties.type_site};
  else return std::nullopt;
}

// Consume and return the leading specifiers, rejecting an empty list.
std::expected<Specifiers, ParseError> read_nonempty_specifiers(ParserTokens &tokens, CompileContext &ctx,
                                                               ScopedSymbolTable &symbols) {
  auto specifiers = read_specifiers(tokens, ctx, symbols);
  if (!specifiers) return specifiers;
  else if (specifiers->keywords.empty() && !specifiers->type)
    return std::unexpected(
        ParseError{.code = ParseErrorCode::ExpectedSpecifier, .site = tokens.peek(), .prefer_token_diagnostic = true});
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
  if (!keyword || token.has_flag(CTokenFlag::Diagnosed) || !is_type_keyword(*keyword)) return std::nullopt;
  else return keyword;
}

std::optional<QualifiedType> typedef_type_at(const Token &token, const ScopedSymbolTable &symbols) {
  if (token.category != lex::TokenCategory::Ident || token.has_flag(CTokenFlag::Diagnosed)) return std::nullopt;
  const auto *found = std::get_if<TypedefName>(symbols.lookup(token.ident_id()));
  return found ? std::optional(found->type) : std::nullopt;
}

bool starts_specifier(const Token &token, const CompileContext &ctx, const ScopedSymbolTable &symbols) {
  return specifier_keyword_at(token, ctx) || typedef_type_at(token, symbols);
}

StorageClass storage_class_of(StorageSpecifier storage) {
  if (storage == StorageSpecifier::Extern) return StorageClass::Extern;
  else if (storage == StorageSpecifier::Static) return StorageClass::Static;
  else if (storage == StorageSpecifier::Register) return StorageClass::Register;
  else return StorageClass::None;
}

StorageDuration storage_duration_of(const DeclarationProperties &properties, const ScopedSymbolTable &symbols) {
  const auto &storage = properties.storage;
  // Thread storage duration (C23 6.2.4p4).
  if (storage.thread_local_site) return StorageDuration::Thread;
  // An object with linkage or 'static' has static duration (C23 6.2.4p3). File scope and 'extern' imply linkage.
  else if (symbols.at_file_scope() || storage.specifier == StorageSpecifier::Static ||
           storage.specifier == StorageSpecifier::Extern)
    return StorageDuration::Static;
  // An object with neither linkage nor 'static' has automatic storage duration (C23 6.2.4p5).
  else return StorageDuration::Automatic;
}

SourceSite storage_site_of(const DeclarationProperties &properties) {
  const auto &storage = properties.storage;
  if (storage.specifier != StorageSpecifier::None) return storage.site;
  else if (storage.thread_local_site) return storage.thread_local_site;
  else if (storage.constexpr_site) return storage.constexpr_site;
  else return storage.auto_site;
}

std::optional<ParseError> function_specifier_error(const DeclarationProperties &properties) {
  const auto &[inline_site, noreturn_site] = properties.function_specifiers;
  if (inline_site) return ParseError{ParseErrorCode::InlineNonFunction, inline_site};
  else if (noreturn_site) return ParseError{ParseErrorCode::NoreturnNonFunction, noreturn_site};
  else return std::nullopt;
}

std::optional<ParseError> alignment_specifier_error(const DeclarationProperties &properties) {
  const auto site = properties.alignas_site;
  if (!site) return std::nullopt;
  else if (properties.storage.specifier == StorageSpecifier::Register)
    return ParseError{ParseErrorCode::AlignasRegister, site};
  else if (properties.storage.specifier == StorageSpecifier::Typedef)
    return ParseError{ParseErrorCode::AlignasWrongDeclType, site};
  else return std::nullopt;
}

std::optional<ParseError> file_scope_storage_error(const DeclarationProperties &properties,
                                                   const ScopedSymbolTable &symbols) {
  if (!symbols.at_file_scope()) return std::nullopt;
  else if (properties.storage.specifier == StorageSpecifier::Register)
    return ParseError{ParseErrorCode::FileScopeRegister, properties.storage.site};
  else if (properties.storage.specifier == StorageSpecifier::Auto)
    return ParseError{ParseErrorCode::FileScopeAuto, properties.storage.site};
  else return std::nullopt;
}

std::optional<ParseError> thread_local_scope_error(const DeclarationProperties &properties,
                                                   const ScopedSymbolTable &symbols) {
  const auto &storage = properties.storage;
  if (storage.thread_local_site && !symbols.at_file_scope() && storage.specifier == StorageSpecifier::None)
    return ParseError{ParseErrorCode::ThreadLocalNonGlobal, storage.thread_local_site};
  else return std::nullopt;
}

std::optional<ParseError> constexpr_type_error(const DeclarationProperties &properties, QualifiedType type,
                                               SourceSite object_site) {
  if (is_function(type.type))
    return ParseError{ParseErrorCode::ConstexprNotVariable, properties.storage.constexpr_site};
  else if (has_qualified_element_or_member(type, is_volatile_or_restrict))
    return ParseError{ParseErrorCode::ConstexprInvalidType, object_site};
  else return std::nullopt;
}

QualifiedType constexpr_object_type_of(QualifiedType type, CompileContext &ctx) {
  // Adding 'const' to an object type cannot fail.
  return *ctx.types().qualify(type, {.is_const = true});
}

std::optional<ParseError> underaligned_error(const DeclarationProperties &properties, TypeRef type,
                                             const DataLayout &layout) {
  if (properties.alignment && properties.alignment < type_alignment(type, layout))
    return ParseError{ParseErrorCode::AlignasUnderaligned, properties.alignas_site};
  else return std::nullopt;
}

bool declares_enum_without_enumerator_list(const DeclarationProperties &properties) {
  return std::holds_alternative<const EnumType *>(properties.type.type) && properties.tag_use == TagUse::Declaration;
}

bool declares_or_defines_tag(const DeclarationProperties &properties) {
  return properties.tag_use && *properties.tag_use != TagUse::Reference;
}

std::optional<ParseError> constexpr_tag_error(const DeclarationProperties &properties) {
  if (properties.storage.constexpr_site && declares_or_defines_tag(properties))
    return ParseError{ParseErrorCode::TagInUnderspecifiedDeclaration, properties.type_site};
  else return std::nullopt;
}

bool defines_untagged_record(const DeclarationProperties &properties) {
  const auto *record = std::get_if<const RecordType *>(&properties.type.type);
  return record && !(*record)->tag() && properties.tag_use == TagUse::Definition;
}

std::expected<DeclarationProperties, ParseError> read_declaration_specifiers(ParserTokens &tokens, CompileContext &ctx,
                                                                             ScopedSymbolTable &symbols) {
  const auto specifiers = read_nonempty_specifiers(tokens, ctx, symbols);
  if (!specifiers) return std::unexpected(specifiers.error());
  else return resolve_specifiers(*specifiers, ctx);
}

std::expected<DeclarationProperties, ParseError>
read_specifier_qualifier_list(ParserTokens &tokens, CompileContext &ctx, ScopedSymbolTable &symbols) {
  const auto properties = read_declaration_specifiers(tokens, ctx, symbols);
  // A specifier-qualifier-list has no storage class (C23 6.7.2.1p1, 6.7.7p1).
  if (const auto site = properties ? storage_site_of(*properties) : SourceSite{})
    return std::unexpected(ParseError{ParseErrorCode::StorageInTypeName, site});
  else if (const auto error = properties ? specifier_list_error(*properties) : std::nullopt)
    return std::unexpected(*error);
  else return properties;
}

std::expected<DeclarationProperties, ParseError>
read_compound_literal_specifiers(ParserTokens &tokens, CompileContext &ctx, ScopedSymbolTable &symbols) {
  const auto specifiers = read_nonempty_specifiers(tokens, ctx, symbols);
  if (!specifiers) return std::unexpected(specifiers.error());
  // Reject a storage-class specifier after another kind of specifier (C23 6.5.2.5p1), and 'extern', 'typedef' and
  // 'auto' anywhere (C23 6.5.2.5p5).
  const auto misplaced = std::ranges::find_if(specifiers->keywords, [&](const Specifier &specifier) {
    return specifier.site == specifiers->misplaced_storage_site || specifier.keyword == Keyword::Extern ||
           specifier.keyword == Keyword::Typedef || specifier.keyword == Keyword::Auto;
  });
  if (misplaced != specifiers->keywords.end())
    return std::unexpected(ParseError{ParseErrorCode::StorageInTypeName, misplaced->site});
  const auto properties = resolve_specifiers(*specifiers, ctx);
  if (!properties) return properties;
  else if (const auto error = specifier_list_error(*properties)) return std::unexpected(*error);
  else return properties;
}

} // namespace pepp::tc::c
