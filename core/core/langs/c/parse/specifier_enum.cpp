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
#include "core/langs/c/parse/tag.hpp"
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
  // The constants in declaration order, to declare again with the enumerated type if a value is outside int.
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
// Return the enumeration constant's value, typed as C23 6.7.2.2p11 requires inside the list.
std::expected<IntegerValue, ParseError> read_enumerator_value(ParserTokens &tokens, CompileContext &ctx,
                                                              ScopedSymbolTable &symbols, const Token &name,
                                                              const std::optional<IntegerValue> &previous) {
  const TypeRef int_type = ctx.builtin_types().get(IntKind::Int);
  // Before C23, every value must fit int.
  const bool before_c23 = ctx.options().std < CStd::C23;
  if (!match(tokens, Punct::Eq)) {
    if (!previous) return IntegerValue{0, int_type};
    const auto next = increment(*previous, ctx);
    if (!next) return std::unexpected(error_at(ParseErrorCode::EnumeratorIncrementTooLarge, name));
    else if (before_c23 && !fits(*next, int_type))
      return std::unexpected(error_at(ParseErrorCode::EnumValueNotInt, name));
    else return *next;
  }
  const auto expression = read_conditional_expression(tokens, ctx, symbols);
  if (!expression) return std::unexpected(expression.error());
  // The expression must be an integer constant expression (C23 6.7.2.2p4).
  const auto value = evaluate_integer_constant(*expression);
  if (!value) return std::unexpected(to_parse_error(value.error()));
  else if (fits(*value, int_type)) return convert_integer(*value, int_type);
  else if (before_c23)
    return std::unexpected(
        ParseError{.code = ParseErrorCode::EnumValueNotInt, .site = expression->site, .quoted_text = name.text});
  else return *value;
}

// <enumerator> ::= <enumeration-constant> ['=' <constant-expression>] (C23 6.7.2.2)
// Declare the enumeration constant, and add it to the list.
std::expected<void, ParseError> read_enumerator(ParserTokens &tokens, CompileContext &ctx, ScopedSymbolTable &symbols,
                                                EnumeratorList &list) {
  const auto name = read_name(tokens, ctx);
  if (!name) return std::unexpected(name.error());
  const auto value = read_enumerator_value(tokens, ctx, symbols, *name, list.previous);
  if (!value) return std::unexpected(value.error());

  // The constant's scope begins after its enumerator (C23 6.2.1p7).
  const EnumerationConstantName constant{{value->type, {}}, *name, value->bits};
  if (const auto declared = declare_identifier(symbols, *name, constant, ctx); !declared) return declared;

  if (is_negative(*value))
    list.negative_bits = std::max<u16>(list.negative_bits, bits::signed_bitcount(as_signed(*value)));
  else list.positive_bits = std::max<u16>(list.positive_bits, bits::unsigned_bitcount(value->bits));
  list.members_representable_by_int &= fits(*value, ctx.builtin_types().get(IntKind::Int));
  list.previous = *value;
  list.constants.emplace_back(name->ident_id(), constant);
  return {};
}

// If a value is outside int, give every constant the enumerated type (C23 6.7.2.2p14).
std::expected<void, ParseError> complete_enumeration(CompileContext &ctx, ScopedSymbolTable &symbols,
                                                     EnumType &enumeration, const EnumeratorList &list,
                                                     SourceSite keyword_site) {
  // Some integer type must represent all the values (C23 6.7.2.2p4).
  if (!ctx.types().complete_enum(enumeration, list.negative_bits, list.positive_bits, ctx.builtin_types()))
    return std::unexpected(ParseError{ParseErrorCode::EnumTooLarge, keyword_site});
  else if (list.members_representable_by_int) return {};
  for (auto [name, constant] : list.constants) {
    constant.value = convert_integer({constant.value, constant.type.type}, &enumeration).bits;
    constant.type = {&enumeration, {}};
    symbols.define(name, constant);
  }
  return {};
}

// '{' <enumerator-list> [','] '}' (C23 6.7.2.2)
// Read the enumerators and complete the enumeration, consuming through the '}'. Callers must consume the '{' first.
std::expected<void, ParseError> read_enumerators(ParserTokens &tokens, CompileContext &ctx, ScopedSymbolTable &symbols,
                                                 EnumType &enumeration, SourceSite keyword_site) {
  EnumeratorList list;
  do {
    if (const auto enumerator = read_enumerator(tokens, ctx, symbols, list); !enumerator) return enumerator;
  } while (match(tokens, Punct::Comma) && !next_is(tokens, Punct::RCurly));
  if (const auto closed = read_punct(tokens, Punct::RCurly, ParseErrorCode::ExpectedRightBrace); !closed) return closed;
  else return complete_enumeration(ctx, symbols, enumeration, list, keyword_site);
}

// 'enum' '{' <enumerator-list> [','] '}' (C23 6.7.2.2)
// Return a new, distinct enumerated type (C23 6.7.2.3p9). Callers must consume the '{' first.
std::expected<EnumSpecifier, ParseError> read_untagged_definition(ParserTokens &tokens, CompileContext &ctx,
                                                                  ScopedSymbolTable &symbols, SourceSite keyword_site) {
  EnumType *type = ctx.types().make_enum({}, nullptr);
  if (const auto read = read_enumerators(tokens, ctx, symbols, *type, keyword_site); !read)
    return std::unexpected(read.error());
  else return EnumSpecifier{.type = type, .has_enumerator_list = true};
}

// 'enum' <identifier> '{' <enumerator-list> [','] '}' (C23 6.7.2.2)
// Declare the tag in the innermost scope and return its completed enumeration. Callers must consume the '{' first.
std::expected<EnumSpecifier, ParseError> read_tag_definition(ParserTokens &tokens, CompileContext &ctx,
                                                             ScopedSymbolTable &symbols, SourceSite keyword_site,
                                                             const Token &name) {
  const IdentID tag = name.ident_id();
  // A tag is in scope just after its name, so bind it before reading the enumerators (C23 6.2.1p7).
  const auto declared = bind_tag(ctx, symbols, symbols.lookup_innermost_tag(tag), Keyword::Enum, keyword_site, name);
  if (!declared) return std::unexpected(declared.error());
  EnumType *const type = std::get<EnumType *>(declared->type);
  // Reject any redefinition, though C23 6.7.2.3p1 allows a compatible one.
  if (declared->being_defined || type->is_complete())
    return std::unexpected(error_at(ParseErrorCode::Redefinition, name, declared->site));
  symbols.define_tag(tag, {.type = type, .site = declared->site, .being_defined = true});
  const auto read = read_enumerators(tokens, ctx, symbols, *type, keyword_site);
  symbols.define_tag(tag, *declared);
  if (!read) return std::unexpected(read.error());
  else return EnumSpecifier{.type = type, .declared_tag = tag, .has_enumerator_list = true};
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
  if (match(tokens, Punct::LCurly)) return read_untagged_definition(tokens, ctx, symbols, keyword_site);
  const auto name = read_name(tokens, ctx);
  if (!name) return std::unexpected(name.error());
  else if (match(tokens, Punct::LCurly)) return read_tag_definition(tokens, ctx, symbols, keyword_site, *name);
  else return read_tag_reference(ctx, symbols, keyword_site, *name);
}

} // namespace pepp::tc::c
