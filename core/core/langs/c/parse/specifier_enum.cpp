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
#include "core/langs/c/parse/specifier_enum.hpp"
#include <algorithm>
#include <optional>
#include <utility>
#include <vector>
#include "core/langs/c/ast/constant_expression.hpp"
#include "core/langs/c/context.hpp"
#include "core/langs/c/parse/expression_conditional.hpp"
#include "core/langs/c/parse/specifier_declaration.hpp"
#include "core/langs/c/parse/tag.hpp"
#include "core/langs/c/parse/type_name.hpp"
#include "core/langs/c/types/arithmetic.hpp"
#include "core/langs/c/types/builtin.hpp"
#include "core/langs/c/types/integer_value.hpp"
#include "core/math/bitmanip/log2.hpp"

namespace pepp::tc::c {

namespace {

// A partly read enumerator list.
struct EnumeratorList {
  // The value of the last enumeration constant. Empty before the first enumerator.
  std::optional<IntegerValue> previous = {};
  // The width in bits of the most negative value, sign bit included. 0 if no value is negative.
  u16 negative_bits = 0;
  // The width in bits of the largest nonnegative value. 0 if no value is above 0.
  u16 positive_bits = 0;
  bool members_representable_by_int = true;
  // In declaration order.
  std::vector<std::pair<IdentID, EnumerationConstantName>> constants = {};
};

// Return the value plus one, in its type or else in a suitably sized non-bit-precise type of the same signedness (C23
// 6.7.2.2p11). Return nullopt if no integer type holds the sum.
std::optional<IntegerValue> increment(IntegerValue value, CompileContext &ctx) {
  const BuiltinTypes &builtins = ctx.builtin_types();
  const bool is_signed = integer_traits(value.type)->is_signed;
  const TypeRef widest = builtins.get(is_signed ? IntKind::LLong : IntKind::ULLong);
  const auto sum = apply_binary(expr::BinaryOp::Add, convert_integer(value, widest), {1, widest}, widest);
  // apply_binary rejects a signed sum past long long, and wraps an unsigned sum past unsigned long long to 0.
  if (!sum || (!is_signed && sum->bits == 0)) return std::nullopt;
  else if (fits(*sum, value.type)) return convert_integer(*sum, value.type);
  // The sum exceeds the maximum of the value's type, so it is positive. A negative width of 1 selects a signed type.
  const auto kind = best_enum_type(is_signed ? 1 : 0, bits::unsigned_bitcount(sum->bits), ctx.layout());
  return convert_integer(*sum, builtins.get(*kind));
}

// ['=' <constant-expression>] (C23 6.7.2.2)
// Return the enumeration constant's value, in the type C23 6.7.2.2p11 gives a first declaration.
std::expected<IntegerValue, ParseError> read_enumerator_value(ParserTokens &tokens, CompileContext &ctx,
                                                              ScopedSymbolTable &symbols, const EnumType &enumeration,
                                                              const Token &name,
                                                              const std::optional<IntegerValue> &previous) {
  const TypeRef int_type = ctx.builtin_types().get(IntKind::Int);
  const TypeRef enumerated_type = &enumeration;
  const bool has_fixed_type = enumeration.has_fixed_underlying_type();
  // Before C23, every value must fit int.
  const bool before_c23 = ctx.options().std < CStd::C23;
  if (!match(tokens, Punct::Eq)) {
    if (!previous) return IntegerValue{0, has_fixed_type ? enumerated_type : int_type};
    const auto next = increment(*previous, ctx);
    // Adding 1 must neither overflow nor wrap a fixed underlying type (C23 6.7.2.2p3).
    if (has_fixed_type && (!next || !fits(*next, enumerated_type)))
      return std::unexpected(error_at(ParseErrorCode::EnumeratorWrapped, name));
    else if (!next) return std::unexpected(error_at(ParseErrorCode::EnumeratorIncrementTooLarge, name));
    else if (before_c23 && !fits(*next, int_type))
      return std::unexpected(error_at(ParseErrorCode::EnumValueNotInt, name));
    else return *next;
  }
  const auto expression = read_conditional_expression(tokens, ctx, symbols);
  if (!expression) return std::unexpected(expression.error());
  // The expression must be an integer constant expression (C23 6.7.2.2p4).
  const auto value = evaluate_integer_constant(*expression);
  if (!value) return std::unexpected(to_parse_error(value.error()));
  // A fixed underlying type must represent the value (C23 6.7.2.2p3).
  else if (has_fixed_type && !fits(*value, enumerated_type))
    return std::unexpected(
        ParseError{.code = ParseErrorCode::EnumeratorTooLarge, .site = expression->site, .quoted_text = name.text});
  else if (has_fixed_type) return convert_integer(*value, enumerated_type);
  else if (fits(*value, int_type)) return convert_integer(*value, int_type);
  else if (before_c23)
    return std::unexpected(
        ParseError{.code = ParseErrorCode::EnumValueNotInt, .site = expression->site, .quoted_text = name.text});
  else return *value;
}

// <enumerator> ::= <enumeration-constant> ['=' <constant-expression>] (C23 6.7.2.2)
// Add the enumeration constant to the list, and declare it unless the enumeration is already defined.
std::expected<void, ParseError> read_enumerator(ParserTokens &tokens, CompileContext &ctx, ScopedSymbolTable &symbols,
                                                const EnumType &enumeration, EnumeratorList &list) {
  const auto name = read_name(tokens, ctx);
  if (!name) return std::unexpected(name.error());
  auto value = read_enumerator_value(tokens, ctx, symbols, enumeration, *name, list.previous);
  if (!value) return std::unexpected(value.error());

  // A redeclared constant keeps its previously declared type (C23 6.7.2.2p11). A value outside that type cannot match,
  // so leave it for check_redefinition to reject.
  const bool is_redefinition = enumeration.is_defined();
  if (is_redefinition) {
    const auto *previous = std::get_if<EnumerationConstantName>(symbols.lookup_innermost(name->ident_id()));
    if (previous && fits(*value, previous->type.type)) value = convert_integer(*value, previous->type.type);
  }
  // The constant's scope begins after its enumerator (C23 6.2.1p7).
  const EnumerationConstantName constant{{value->type, {}}, *name, value->bits};
  // A redefinition reuses the constants its first definition declared (C23 6.7.2.2p13).
  if (!is_redefinition) {
    if (const auto declared = declare_identifier(symbols, *name, constant, ctx); !declared) return declared;
  }

  if (is_negative(*value))
    list.negative_bits = std::max<u16>(list.negative_bits, bits::signed_bitcount(as_signed(*value)));
  else list.positive_bits = std::max<u16>(list.positive_bits, bits::unsigned_bitcount(value->bits));
  list.members_representable_by_int &= fits(*value, ctx.builtin_types().get(IntKind::Int));
  list.previous = *value;
  list.constants.emplace_back(name->ident_id(), constant);
  return {};
}

// Returns the constant's value converted to the enumeration's underlying type.
u64 underlying_bits(const EnumerationConstantName &constant, const EnumType &enumeration) {
  return convert_integer({constant.value, constant.type.type}, &enumeration).bits;
}

// Define the enumeration with the list's enumerators, first choosing an integer type if it has no fixed underlying
// type.
std::expected<void, ParseError> define_enumeration(CompileContext &ctx, ScopedSymbolTable &symbols,
                                                   EnumType &enumeration, const EnumeratorList &list,
                                                   SourceSite keyword_site) {
  // Some integer type must represent all the values (C23 6.7.2.2p4).
  if (!enumeration.is_complete() &&
      !ctx.types().complete_enum(enumeration, list.negative_bits, list.positive_bits, ctx.builtin_types()))
    return std::unexpected(ParseError{ParseErrorCode::EnumTooLarge, keyword_site});
  // Without a fixed underlying type, give every constant the enumerated type if any value is outside int (C23
  // 6.7.2.2p14).
  const bool use_enumerated_type = !enumeration.has_fixed_underlying_type() && !list.members_representable_by_int;
  std::vector<Enumerator> enumerators;
  for (auto [name, constant] : list.constants) {
    if (use_enumerated_type) {
      constant.value = underlying_bits(constant, enumeration);
      constant.type = {&enumeration, {}};
      symbols.define(name, constant);
    }
    enumerators.push_back({name, constant.value});
  }
  ctx.types().define_enum(enumeration, enumerators);
  return {};
}

// '{' <enumerator-list> [','] '}' (C23 6.7.2.2)
// Return the enumerator list, consuming through the '}'. Callers must consume the '{' first.
std::expected<EnumeratorList, ParseError> read_enumerators(ParserTokens &tokens, CompileContext &ctx,
                                                           ScopedSymbolTable &symbols, const EnumType &enumeration) {
  EnumeratorList list;
  do {
    if (const auto enumerator = read_enumerator(tokens, ctx, symbols, enumeration, list); !enumerator)
      return std::unexpected(enumerator.error());
  } while (match(tokens, Punct::Comma) && !next_is(tokens, Punct::RCurly));
  if (const auto closed = read_punct(tokens, Punct::RCurly, ParseErrorCode::ExpectedRightBrace); !closed)
    return std::unexpected(closed.error());
  else return list;
}

// Returns an error unless the standard is C23 and the list's enumerators match the enumeration's in any order (C23
// 6.2.7p1, 6.7.2.3p1). Any order is allowed because 6.2.7p1 orders only structure members. Callers must pass a defined
// enumeration.
std::expected<void, ParseError> check_redefinition(const CompileContext &ctx, const EnumType &enumeration,
                                                   const EnumeratorList &list, const Token &name,
                                                   SourceSite previous_site) {
  if (ctx.options().std < CStd::C23)
    return std::unexpected(error_at(ParseErrorCode::Redefinition, name, previous_site));
  std::vector<Enumerator> enumerators;
  bool representable = true;
  for (const auto &[identifier, constant] : list.constants) {
    // Check the range too, since a value outside the underlying type can convert to an enumerator's bits.
    representable &= fits({constant.value, constant.type.type}, &enumeration);
    enumerators.push_back({identifier, underlying_bits(constant, enumeration)});
  }
  if (!representable || !std::ranges::is_permutation(enumeration.enumerators(), enumerators))
    return std::unexpected(error_at(ParseErrorCode::IncompatibleRedefinition, name, previous_site));
  else return {};
}

// Return the identifier after 'enum', or nullopt if '{' or a ':' starting an enum type specifier comes next.
std::expected<std::optional<Token>, ParseError> read_optional_identifier(ParserTokens &tokens, CompileContext &ctx,
                                                                         const ScopedSymbolTable &symbols) {
  if (next_is(tokens, Punct::LCurly) || starts_type_name_after(tokens, Punct::Colon, ctx, symbols)) return std::nullopt;
  else if (const auto name = read_name(tokens, ctx); !name) return std::unexpected(name.error());
  else return *name;
}

// <enum-type-specifier> ::= ':' <specifier-qualifier-list> (C23 6.7.2.2)
// Return the fixed underlying type, or null if no enum type specifier starts here. A ':' not followed by a type belongs
// to the enclosing construct (e.g., a '_Generic' association), so leave it unconsumed.
std::expected<const BuiltinType *, ParseError> read_enum_type_specifier(ParserTokens &tokens, CompileContext &ctx,
                                                                        ScopedSymbolTable &symbols) {
  if (!starts_type_name_after(tokens, Punct::Colon, ctx, symbols)) return nullptr;
  const Token &colon = tokens.advance();
  const auto properties = read_specifier_qualifier_list(tokens, ctx, symbols);
  if (!properties) return std::unexpected(properties.error());
  // Read the type before checking the standard, since recovery treats a type keyword as the start of the next
  // declaration.
  else if (ctx.options().std < CStd::C23)
    return std::unexpected(ParseError{ParseErrorCode::EnumFixedUnderlyingTypeRequiresC23, colon});
  // The underlying type must be an integer type other than an enumeration or a bit-precise type (C23 6.7.2.2p5). Drop
  // any qualifiers, as GCC and Clang do.
  const auto *builtin = std::get_if<const BuiltinType *>(&properties->type.type);
  if (!builtin || !is_integer(*builtin))
    return std::unexpected(ParseError{ParseErrorCode::EnumInvalidUnderlying, properties->type_site});
  else return *builtin;
}

// 'enum' [<enum-type-specifier>] '{' <enumerator-list> [','] '}' (C23 6.7.2.2)
// Return a new, distinct enumerated type (C23 6.7.2.3p9). Callers must consume the '{' first.
std::expected<EnumSpecifier, ParseError> read_untagged_definition(ParserTokens &tokens, CompileContext &ctx,
                                                                  ScopedSymbolTable &symbols, SourceSite keyword_site,
                                                                  const BuiltinType *fixed_underlying_type) {
  EnumType *type = ctx.types().make_enum({}, fixed_underlying_type);
  const auto list = read_enumerators(tokens, ctx, symbols, *type);
  if (!list) return std::unexpected(list.error());
  else if (const auto defined = define_enumeration(ctx, symbols, *type, *list, keyword_site); !defined)
    return std::unexpected(defined.error());
  else return EnumSpecifier{.type = type, .has_enumerator_list = true};
}

// Returns the innermost scope's declaration of the enumeration tag, declaring one if there is none. Rejects a fixed
// underlying type differing from the earlier declaration's (C23 6.7.2.2p7), and a tag declared both with and without
// one.
std::expected<TagDecl, ParseError> declare_enum_tag(CompileContext &ctx, ScopedSymbolTable &symbols,
                                                    SourceSite keyword_site, const Token &name,
                                                    const BuiltinType *fixed_underlying_type) {
  const TagDecl *previous = symbols.lookup_innermost_tag(name.ident_id());
  const auto declared = bind_tag(ctx, symbols, previous, Keyword::Enum, keyword_site, name, fixed_underlying_type);
  if (!declared) return declared;
  const EnumType *type = std::get<EnumType *>(declared->type);
  if (type->has_fixed_underlying_type() != (fixed_underlying_type != nullptr))
    return std::unexpected(error_at(ParseErrorCode::EnumRedeclareFixedMismatch, name, declared->site));
  else if (fixed_underlying_type && type->underlying_type() != fixed_underlying_type)
    return std::unexpected(error_at(ParseErrorCode::EnumRedeclareTypeMismatch, name, declared->site));
  else return declared;
}

// 'enum' <identifier> [<enum-type-specifier>] '{' <enumerator-list> [','] '}' (C23 6.7.2.2)
// Define the tag's enumeration in the innermost scope, or check a redefinition against it, and return the enumeration
// (C23 6.7.2.3p4). Callers must consume the '{' first.
std::expected<EnumSpecifier, ParseError> read_tag_definition(ParserTokens &tokens, CompileContext &ctx,
                                                             ScopedSymbolTable &symbols, SourceSite keyword_site,
                                                             const Token &name,
                                                             const BuiltinType *fixed_underlying_type) {
  const IdentID tag = name.ident_id();
  // A tag is in scope just after its name, so bind it before reading the enumerators (C23 6.2.1p7).
  const auto declared = declare_enum_tag(ctx, symbols, keyword_site, name, fixed_underlying_type);
  if (!declared) return std::unexpected(declared.error());
  // Reject a tag redefined inside its own enumerator list (C23 6.7.2.3p1).
  else if (declared->being_defined)
    return std::unexpected(error_at(ParseErrorCode::Redefinition, name, declared->site));
  EnumType *const type = std::get<EnumType *>(declared->type);
  const bool was_defined = type->is_defined();
  symbols.define_tag(tag, {.type = type, .site = declared->site, .being_defined = true});
  const auto list = read_enumerators(tokens, ctx, symbols, *type);
  symbols.define_tag(tag, *declared);
  if (!list) return std::unexpected(list.error());
  const auto defined = was_defined ? check_redefinition(ctx, *type, *list, name, declared->site)
                                   : define_enumeration(ctx, symbols, *type, *list, keyword_site);
  if (!defined) return std::unexpected(defined.error());
  // Point later notes at the first definition.
  else if (!was_defined) symbols.define_tag(tag, {type, name});
  return EnumSpecifier{.type = type, .declared_tag = tag, .has_enumerator_list = true};
}

// 'enum' <identifier> <enum-type-specifier> (C23 6.7.2.2)
// Declare the tag in the innermost scope and return its complete enumeration (C23 6.7.2.3p6).
std::expected<EnumSpecifier, ParseError> read_tag_declaration(CompileContext &ctx, ScopedSymbolTable &symbols,
                                                              SourceSite keyword_site, const Token &name,
                                                              const BuiltinType *fixed_underlying_type) {
  const auto declared = declare_enum_tag(ctx, symbols, keyword_site, name, fixed_underlying_type);
  if (!declared) return std::unexpected(declared.error());
  else
    return EnumSpecifier{
        .type = std::get<EnumType *>(declared->type), .declared_tag = name.ident_id(), .has_enumerator_list = false};
}

// 'enum' <identifier> (C23 6.7.2.2)
// Return the tag's visible enumeration. Reject an undeclared tag or an incomplete enumeration (C23 6.7.2.3p2).
std::expected<EnumSpecifier, ParseError> read_tag_reference(CompileContext &ctx, ScopedSymbolTable &symbols,
                                                            SourceSite keyword_site, const Token &name) {
  const TagDecl *visible = symbols.lookup_tag(name.ident_id());
  if (!visible) return std::unexpected(error_at(ParseErrorCode::ForwardReferenceToEnum, name));
  const auto declared = bind_tag(ctx, symbols, visible, Keyword::Enum, keyword_site, name);
  if (!declared) return std::unexpected(declared.error());
  const EnumType *type = std::get<EnumType *>(declared->type);
  if (!type->is_complete()) return std::unexpected(error_at(ParseErrorCode::ForwardReferenceToEnum, name));
  else return EnumSpecifier{.type = type, .has_enumerator_list = false};
}

} // namespace

std::expected<EnumSpecifier, ParseError> read_enum_specifier(ParserTokens &tokens, CompileContext &ctx,
                                                             ScopedSymbolTable &symbols, SourceSite keyword_site) {
  const auto name = read_optional_identifier(tokens, ctx, symbols);
  if (!name) return std::unexpected(name.error());
  const auto type = read_enum_type_specifier(tokens, ctx, symbols);
  if (!type) return std::unexpected(type.error());
  else if (match(tokens, Punct::LCurly))
    return *name ? read_tag_definition(tokens, ctx, symbols, keyword_site, **name, *type)
                 : read_untagged_definition(tokens, ctx, symbols, keyword_site, *type);
  else if (!*name) return std::unexpected(missing_syntax(ParseErrorCode::ExpectedLeftBrace, tokens));
  else if (*type) return read_tag_declaration(ctx, symbols, keyword_site, **name, *type);
  else return read_tag_reference(ctx, symbols, keyword_site, **name);
}

} // namespace pepp::tc::c
