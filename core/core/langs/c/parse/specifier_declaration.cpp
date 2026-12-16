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
#include <optional>
#include <span>
#include <variant>
#include <vector>
#include "core/langs/c/ast/constant_expression.hpp"
#include "core/langs/c/lex/token_enum.hpp"
#include "core/langs/c/parse/expression_comma.hpp"
#include "core/langs/c/parse/expression_conditional.hpp"
#include "core/langs/c/parse/specifier_builtin.hpp"
#include "core/langs/c/parse/specifier_enum.hpp"
#include "core/langs/c/parse/specifier_record.hpp"
#include "core/langs/c/parse/type_name.hpp"
#include "core/langs/c/types/bit_int.hpp"
#include "core/langs/c/types/builtin.hpp"

namespace pepp::tc::c {

namespace {

struct Specifier {
  Keyword keyword;
  SourceSite site;
};

struct BaseType {
  QualifiedType type;
  SourceSite site;
  // Falsey unless the specifier declares a tag.
  IdentID declared_tag = {};
  // Null unless the specifier is a struct-or-union specifier.
  const RecordType *record = nullptr;
  bool has_enumerator_list = false;
};

struct Specifiers {
  // In source order.
  std::vector<Specifier> keywords;
  // Set by a typedef name, a typeof specifier, or a struct, union or enum specifier.
  std::optional<BaseType> type;
  // The width of the first _BitInt, or null if there is none. Owned by the long arena.
  const Expression *bit_int_width = nullptr;
  // Unset if there are no specifiers.
  SourceSite last_site;
};

// Returns the storage-class specifier, or None.
StorageSpecifier storage_specifier_of(Keyword keyword) {
  switch (keyword) {
  case Keyword::Extern: return StorageSpecifier::Extern;
  case Keyword::Static: return StorageSpecifier::Static;
  case Keyword::Typedef: return StorageSpecifier::Typedef;
  case Keyword::Register: return StorageSpecifier::Register;
  default: return StorageSpecifier::None;
  }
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

// Consume the parenthesized width after a _BitInt keyword and return its expression.
std::expected<const Expression *, ParseError> read_bit_int_width(ParserTokens &tokens, CompileContext &ctx,
                                                                 ScopedSymbolTable &symbols) {
  if (const auto open = read_punct(tokens, Punct::LParen, ParseErrorCode::ExpectedLeftParen); !open)
    return std::unexpected(open.error());
  auto width = read_conditional_expression(tokens, ctx, symbols);
  if (!width) return std::unexpected(width.error());
  else if (const auto closed = read_punct(tokens, Punct::RParen, ParseErrorCode::ExpectedRightParen); !closed)
    return std::unexpected(closed.error());
  else return ctx.long_arena().make<Expression>(std::move(*width));
}

// Consume the parenthesized type name or expression after a typeof operator and return its type (C23 6.7.2.5p4). An
// expression operand keeps its qualifiers and array type.
std::expected<QualifiedType, ParseError> read_typeof_operand(ParserTokens &tokens, CompileContext &ctx,
                                                             ScopedSymbolTable &symbols) {
  if (starts_parenthesized_type_name(tokens, ctx, symbols)) return read_parenthesized_type_name(tokens, ctx, symbols);
  else if (const auto open = read_punct(tokens, Punct::LParen, ParseErrorCode::ExpectedLeftParen); !open)
    return std::unexpected(open.error());
  const auto operand = read_comma_expression(tokens, ctx, symbols);
  if (!operand) return std::unexpected(operand.error());
  else if (const auto closed = read_punct(tokens, Punct::RParen, ParseErrorCode::ExpectedRightParen); !closed)
    return std::unexpected(closed.error());
  else return operand->type;
}

// Consume the argument after a typeof or typeof_unqual keyword and return its type. typeof_unqual removes the type's
// qualifiers (C23 6.7.2.5p5).
std::expected<QualifiedType, ParseError> read_typeof_type(ParserTokens &tokens, CompileContext &ctx,
                                                          ScopedSymbolTable &symbols, Keyword keyword) {
  const auto operand = read_typeof_operand(tokens, ctx, symbols);
  if (operand && keyword == Keyword::TypeofUnqual) return ctx.types().unqualified(*operand);
  else return operand;
}

// Consume and return the leading specifiers.
std::expected<Specifiers, ParseError> read_specifiers(ParserTokens &tokens, CompileContext &ctx,
                                                      ScopedSymbolTable &symbols) {
  Specifiers result;
  bool has_type = false;
  while (const auto specifier = specifier_at(tokens.peek(), ctx, symbols, has_type)) {
    result.last_site = tokens.advance();
    const auto *keyword = std::get_if<Keyword>(&*specifier);
    if (keyword && (*keyword == Keyword::Typeof || *keyword == Keyword::TypeofUnqual)) {
      const auto type = read_typeof_type(tokens, ctx, symbols, *keyword);
      if (!type) return std::unexpected(type.error());
      else if (result.type) return std::unexpected(ParseError{ParseErrorCode::ConflictingTypes, result.last_site});
      result.type = BaseType{*type, result.last_site};
      has_type = true;
    } else if (keyword && (*keyword == Keyword::Struct || *keyword == Keyword::Union)) {
      const auto struct_or_union = read_struct_or_union_specifier(tokens, ctx, symbols, *keyword, result.last_site);
      if (!struct_or_union) return std::unexpected(struct_or_union.error());
      else if (result.type) return std::unexpected(ParseError{ParseErrorCode::ConflictingTypes, result.last_site});
      result.type =
          BaseType{{struct_or_union->type, {}}, result.last_site, struct_or_union->declared_tag, struct_or_union->type};
      has_type = true;
    } else if (keyword && *keyword == Keyword::Enum) {
      const auto enumeration = read_enum_specifier(tokens, ctx, symbols, result.last_site);
      if (!enumeration) return std::unexpected(enumeration.error());
      else if (result.type) return std::unexpected(ParseError{ParseErrorCode::ConflictingTypes, result.last_site});
      result.type = BaseType{.type = {enumeration->type, {}},
                             .site = result.last_site,
                             .declared_tag = enumeration->declared_tag,
                             .has_enumerator_list = enumeration->has_enumerator_list};
      has_type = true;
    } else if (keyword) {
      result.keywords.push_back({*keyword, result.last_site});
      has_type = has_type || is_builtin_type_specifier(*keyword);
      if (*keyword == Keyword::BitInt) {
        const auto width = read_bit_int_width(tokens, ctx, symbols);
        if (!width) return std::unexpected(width.error());
        else if (!result.bit_int_width) result.bit_int_width = *width;
      }
    } else {
      result.type = BaseType{std::get<QualifiedType>(*specifier), result.last_site};
      has_type = true;
    }
  }
  return result;
}

struct Storage {
  StorageSpecifier specifier = StorageSpecifier::None;
  // Unset for None.
  SourceSite site = {};
};

// Returns the storage-class specifier, or None, and its site. Rejects a second specifier.
std::expected<Storage, ParseError> select_storage(std::span<const Specifier> specifiers) {
  Storage storage;
  for (const auto &[keyword, site] : specifiers) {
    const auto selected = storage_specifier_of(keyword);
    if (selected == StorageSpecifier::None) continue;
    else if (storage.specifier != StorageSpecifier::None)
      return std::unexpected(ParseError{ParseErrorCode::ConflictingStorage, site});
    else storage = {selected, site};
  }
  return storage;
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
  std::optional<SourceSite> first_type_site;
  for (const auto &specifier : specifiers.keywords) {
    if (!is_builtin_type_specifier(specifier.keyword)) {
      const bool is_storage = storage_specifier_of(specifier.keyword) != StorageSpecifier::None;
      // _Atomic is a qualifier but is unsupported, so reject it.
      const bool atomic = specifier.keyword == Keyword::Atomic;
      if (!is_storage && (!is_type_qualifier(specifier.keyword) || atomic))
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
  else if (type_specifiers.empty() && standard != CStd::C89)
    return std::unexpected(ParseError{.code = ParseErrorCode::ExpectedType,
                                      .site = site_after_token(specifiers.last_site),
                                      .prefer_token_diagnostic = true});
  const auto site = first_type_site ? *first_type_site : specifiers.keywords.front().site;
  if (!type_specifiers.is_bit_int()) return BaseType{{ctx.builtin_types().get(type_specifiers.kind()), {}}, site};
  else if (const auto bit_int = select_bit_int(*specifiers.bit_int_width, type_specifiers.is_unsigned(), ctx); !bit_int)
    return std::unexpected(bit_int.error());
  else return BaseType{*bit_int, site};
}

struct Qualifiers {
  TypeQualifiers qualifiers;
  // The first qualifier.
  std::optional<SourceSite> first_site;
  // The first `restrict`.
  std::optional<SourceSite> restrict_site;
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
  const auto storage = select_storage(specifiers.keywords);
  if (!storage) return std::unexpected(storage.error());
  const auto base = select_base_type(specifiers, ctx);
  if (!base) return std::unexpected(base.error());
  const auto [qualifiers, first_site, restrict_site] = collect_qualifiers(specifiers.keywords);
  // The base type is valid, so an error here comes from this declaration's qualifiers.
  if (const auto type = ctx.types().qualify(base->type, qualifiers); type)
    return DeclarationProperties{*type,        storage->specifier,       base->site, storage->site, base->declared_tag,
                                 base->record, base->has_enumerator_list};
  else if (type.error() == TypeQualifierError::QualifiedFunction)
    return std::unexpected(ParseError{ParseErrorCode::QualifiedFunction, *first_site});
  else return std::unexpected(ParseError{ParseErrorCode::RestrictedObject, *restrict_site});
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

bool declares_enum_without_enumerator_list(const DeclarationProperties &properties) {
  return std::holds_alternative<const EnumType *>(properties.type.type) && properties.declared_tag &&
         !properties.has_enumerator_list;
}

std::expected<DeclarationProperties, ParseError> read_declaration_specifiers(ParserTokens &tokens, CompileContext &ctx,
                                                                             ScopedSymbolTable &symbols) {
  const auto specifiers = read_specifiers(tokens, ctx, symbols);
  if (!specifiers) return std::unexpected(specifiers.error());
  else if (specifiers->keywords.empty() && !specifiers->type)
    return std::unexpected(
        ParseError{.code = ParseErrorCode::ExpectedSpecifier, .site = tokens.peek(), .prefer_token_diagnostic = true});
  else return resolve_specifiers(*specifiers, ctx);
}

std::expected<DeclarationProperties, ParseError>
read_specifier_qualifier_list(ParserTokens &tokens, CompileContext &ctx, ScopedSymbolTable &symbols) {
  const auto properties = read_declaration_specifiers(tokens, ctx, symbols);
  // A specifier-qualifier-list has no storage class (C23 6.7.2.1p1, 6.7.7p1).
  if (properties && properties->storage != StorageSpecifier::None)
    return std::unexpected(ParseError{ParseErrorCode::StorageInTypeName, properties->storage_site});
  // Only a declaration may have an enum type specifier without an enumerator list (C23 6.7.2.2p6).
  else if (properties && declares_enum_without_enumerator_list(*properties))
    return std::unexpected(ParseError{ParseErrorCode::EnumBaseInTypeSpecifier, properties->type_site});
  else return properties;
}

} // namespace pepp::tc::c
