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
#include <span>
#include <vector>
#include "core/langs/c/ast/constant_expression.hpp"
#include "core/langs/c/context.hpp"
#include "core/langs/c/parse/attribute_warning.hpp"
#include "core/langs/c/parse/expression.hpp"
#include "core/langs/c/parse/gnu_attribute.hpp"
#include "core/langs/c/parse/ordinary_identifier.hpp"
#include "core/langs/c/parse/specifier_declaration.hpp"
#include "core/langs/c/parse/type_name.hpp"
#include "core/langs/c/types/arithmetic.hpp"
#include "core/langs/c/types/builtin.hpp"
#include "core/langs/c/types/integer_value.hpp"
#include "core/math/bitmanip/log2.hpp"

namespace pepp::tc::c {

namespace {

struct ParsedEnumerator {
  IdentID name;
  EnumerationConstantName constant;
};

// Returns the constant's value in its type.
IntegerValue integer_value(const EnumerationConstantName &constant) { return {constant.value, constant.type.type}; }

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
IntegerValue parse_enumerator_value(ParserState &parser, const EnumType &enumeration, const Token &name,
                                    std::span<const ParsedEnumerator> constants) {
  const TypeRef int_type = parser.ctx.builtin_types().get(IntKind::Int);
  const TypeRef enumerated_type = &enumeration;
  const bool has_fixed_type = enumeration.has_fixed_underlying_type();
  if (!match(parser.tokens, Punct::Eq)) {
    if (constants.empty()) return IntegerValue{0, has_fixed_type ? enumerated_type : int_type};
    const auto next = increment(integer_value(constants.back().constant), parser.ctx);
    // Adding 1 must neither overflow nor wrap a fixed underlying type (C23 6.7.2.2p3).
    if (has_fixed_type && (!next || !fits(*next, enumerated_type)))
      throw error_at(ParseErrorCode::EnumeratorWrapped, name);
    else if (!next) throw error_at(ParseErrorCode::EnumeratorIncrementTooLarge, name);
    else return *next;
  }
  const auto expression = parse_conditional_expression(parser);
  // The expression must be an integer constant expression (C23 6.7.2.2p4).
  const auto value = evaluate_integer_constant(expression);
  if (!value) throw to_parse_error(value.error());
  // A fixed underlying type must represent the value (C23 6.7.2.2p3).
  else if (has_fixed_type && !fits(*value, enumerated_type))
    throw ParseError{ParseErrorCode::EnumeratorTooLarge, expression.site, name.text};
  else if (has_fixed_type) return convert_integer(*value, enumerated_type);
  else if (fits(*value, int_type)) return convert_integer(*value, int_type);
  else return *value;
}

// <enumerator> ::= <enumeration-constant> [<attribute-specifier-sequence>] <gnu-attributes>
//                  ['=' <constant-expression>] (C23 6.7.2.2)
// Append the enumeration constant, and declare it unless the enumeration is already defined.
void parse_enumerator(ParserState &parser, const EnumType &enumeration, std::vector<ParsedEnumerator> &constants) {
  const auto name = expect_name(parser.tokens, parser.ctx);
  auto attributes = parse_attribute_specifier_sequence(parser.tokens, parser.ctx);
  report_misplaced_attributes(attributes, AttributeSubject::Enumerator, parser.ctx);
  attributes.entity.merge(parse_gnu_attributes(parser.tokens, parser.ctx).entity);
  const DeprecatedEntityScope scope(parser, attributes.entity.deprecated);
  auto value = parse_enumerator_value(parser, enumeration, name, constants);
  if (parser.ctx.options().std < LangStandard::C23 && !fits(value, parser.ctx.builtin_types().get(IntKind::Int)))
    throw error_at(ParseErrorCode::EnumeratorNotInt, name);

  // A redeclared constant keeps its previously declared type (C23 6.7.2.2p11). A value outside that type cannot match,
  // so leave it for check_redefinition to reject.
  const bool is_redefinition = enumeration.is_defined();
  if (is_redefinition) {
    const auto *previous = std::get_if<EnumerationConstantName>(parser.symbols.lookup_innermost(name.ident_id()));
    if (previous && fits(value, previous->type.type)) value = convert_integer(value, previous->type.type);
  }
  // The constant's scope begins after its enumerator (C23 6.2.1p7).
  const EnumerationConstantName constant{{value.type, {}}, name, value.bits, attributes.entity.deprecated};
  // A redefinition reuses the constants its first definition declared (C23 6.7.2.2p13).
  if (!is_redefinition) declare_identifier(parser.symbols, name, constant, parser.ctx);
  constants.push_back({name.ident_id(), constant});
}

// Returns the constant's value converted to the enumeration's underlying type.
u64 underlying_bits(const EnumerationConstantName &constant, const BuiltinType *underlying) {
  return convert_integer(integer_value(constant), underlying).bits;
}

// Define the enumeration with an enumerator for each constant, first choosing an integer type if it has no fixed
// underlying type.
void define_enumeration(CompileContext &ctx, ScopedSymbolTable &symbols, EnumType &enumeration,
                        std::span<const ParsedEnumerator> constants, SourceSite keyword_site) {
  u16 negative_bits = 0, positive_bits = 0;
  bool members_representable_by_int = true;
  for (const auto &[_, constant] : constants) {
    const IntegerValue value = integer_value(constant);
    if (is_negative(value)) negative_bits = std::max<u16>(negative_bits, bits::signed_bitcount(as_signed(value)));
    else positive_bits = std::max<u16>(positive_bits, bits::unsigned_bitcount(value.bits));
    members_representable_by_int &= fits(value, ctx.builtin_types().get(IntKind::Int));
  }
  const BuiltinType *underlying = enumeration.underlying_type();
  if (!underlying) {
    // Some integer type must represent all the values (C23 6.7.2.2p4).
    const auto kind = best_enum_type(negative_bits, positive_bits, ctx.layout());
    if (!kind) throw ParseError{ParseErrorCode::EnumTooLarge, keyword_site};
    underlying = ctx.builtin_types().get(*kind);
  }
  // Without a fixed underlying type, give every constant the enumerated type if any value is outside int (C23
  // 6.7.2.2p14).
  const bool use_enumerated_type = !enumeration.has_fixed_underlying_type() && !members_representable_by_int;
  std::vector<Enumerator> enumerators;
  for (auto [name, constant] : constants) {
    if (use_enumerated_type) {
      constant.value = underlying_bits(constant, underlying);
      constant.type = {&enumeration, {}};
      symbols.define(name, constant);
    }
    enumerators.push_back({name, constant.value});
  }
  ctx.types().define_enum(enumeration, underlying, enumerators);
}

// '{' <enumerator-list> [','] '}' (C23 6.7.2.2)
// Return the enumeration constants in declaration order, consuming through the '}'. Callers must consume the '{' first.
std::vector<ParsedEnumerator> parse_enumerator_list(ParserState &parser, const EnumType &enumeration) {
  const BracketScope bracket(parser);
  std::vector<ParsedEnumerator> constants;
  do {
    parse_enumerator(parser, enumeration, constants);
  } while (match_separator(parser.tokens));
  expect_punct(parser.tokens, Punct::RBrace);
  return constants;
}

// Reject constants that differ from the enumeration's enumerators, ignoring order (C23 6.2.7p1, 6.7.2.3p1).
void check_redefinition(const EnumType &enumeration, std::span<const ParsedEnumerator> constants, const Token &name,
                        SourceSite previous_site) {
  std::vector<Enumerator> enumerators;
  bool representable = true;
  for (const auto &[identifier, constant] : constants) {
    // Check the range too, since a value outside the underlying type can convert to an enumerator's bits.
    representable &= fits(integer_value(constant), &enumeration);
    enumerators.push_back({identifier, underlying_bits(constant, enumeration.underlying_type())});
  }
  if (!representable || !std::ranges::is_permutation(enumeration.enumerators(), enumerators))
    throw error_at(ParseErrorCode::IncompatibleRedefinition, name, previous_site);
}

// Return the identifier after 'enum', or nullopt if '{' or a ':' starting an enum type specifier comes next.
std::optional<Token> parse_optional_identifier(Cursor &tokens, CompileContext &ctx, const ScopedSymbolTable &symbols) {
  if (next_is(tokens, Punct::LBrace) || starts_type_name_after(tokens, Punct::Colon, ctx, symbols)) return std::nullopt;
  return expect_name(tokens, ctx);
}

// <enum-type-specifier> ::= ':' <specifier-qualifier-list> (C23 6.7.2.2)
// Return the fixed underlying type, or null if no enum type specifier starts here. A ':' not followed by a type belongs
// to the enclosing construct (e.g., a '_Generic' association), so leave it unconsumed.
const BuiltinType *parse_enum_type_specifier(ParserState &parser) {
  if (!starts_type_name_after(parser.tokens, Punct::Colon, parser.ctx, parser.symbols)) return nullptr;
  const Token &colon = parser.tokens.advance();
  const auto specifiers = parse_specifier_qualifier_list(parser);
  // C23 6.7.5p2 excludes 'alignas' from an enum type specifier.
  if (specifiers.alignas_site) throw ParseError{ParseErrorCode::AlignasInTypeName, specifiers.alignas_site};
  // Read the type before checking the standard, since recovery treats a type keyword as the start of the next
  // declaration.
  else if (parser.ctx.options().std < LangStandard::C23)
    throw ParseError{ParseErrorCode::EnumFixedUnderlyingTypeRequiresC23, colon};
  // The underlying type must be an integer type other than an enumeration or a bit-precise type (C23 6.7.2.2p5). Drop
  // any qualifiers, as GCC and Clang do.
  const auto type = parser.ctx.types().canonical_type(specifiers.type);
  const auto *builtin = std::get_if<const BuiltinType *>(&type.type);
  if (!builtin || !is_integer(*builtin)) throw ParseError{ParseErrorCode::EnumInvalidUnderlying, specifiers.type_site};
  else return *builtin;
}

// 'enum' [<enum-type-specifier>] '{' <enumerator-list> [','] '}' (C23 6.7.2.2)
// Return a new, distinct enumerated type (C23 6.7.2.3p9). Callers must consume the '{' first.
TagSpecifier parse_untagged_definition(ParserState &parser, SourceSite keyword_site,
                                       const BuiltinType *fixed_underlying_type) {
  EnumType *type = parser.ctx.types().make_enum({}, fixed_underlying_type);
  const auto constants = parse_enumerator_list(parser, *type);
  define_enumeration(parser.ctx, parser.symbols, *type, constants, keyword_site);
  return TagSpecifier{type, TagUse::Definition};
}

// Returns the innermost scope's declaration of the enumeration tag, declaring one if there is none. Rejects a fixed
// underlying type differing from the earlier declaration's (C23 6.7.2.2p7), and a tag declared both with and without
// one.
TagDecl declare_enum_tag(CompileContext &ctx, ScopedSymbolTable &symbols, SourceSite keyword_site, const Token &name,
                         const BuiltinType *fixed_underlying_type) {
  const auto declared = bind_tag(symbols, TagUse::Declaration, Keyword::Enum, keyword_site, name,
                                 [&] { return ctx.types().make_enum(name.ident_id(), fixed_underlying_type); });
  const EnumType *type = std::get<EnumType *>(declared.type);
  if (type->has_fixed_underlying_type() != (fixed_underlying_type != nullptr))
    throw error_at(ParseErrorCode::EnumRedeclareFixedMismatch, name, declared.site);
  else if (fixed_underlying_type && type->underlying_type() != fixed_underlying_type)
    throw error_at(ParseErrorCode::EnumRedeclareTypeMismatch, name, declared.site);
  else return declared;
}

// 'enum' <identifier> (C23 6.7.2.2)
// Return the tag's visible enumeration. Reject an undeclared tag or an incomplete enumeration (C23 6.7.2.3p2).
TagSpecifier parse_tag_reference(ParserState &parser, SourceSite keyword_site, const Token &name) {
  const auto declared = bind_tag(parser.symbols, TagUse::Reference, Keyword::Enum, keyword_site, name,
                                 [&]() -> TagType { throw error_at(ParseErrorCode::ForwardReferenceToEnum, name); });
  const EnumType *type = std::get<EnumType *>(declared.type);
  if (!type->is_complete()) throw error_at(ParseErrorCode::ForwardReferenceToEnum, name);
  report_deprecated_use(parser, name, declared.deprecated);
  return TagSpecifier{type, TagUse::Reference};
}

} // namespace

TagSpecifier parse_enum_specifier(ParserState &parser, SourceSite keyword_site) {
  const auto name = parse_optional_identifier(parser.tokens, parser.ctx, parser.symbols);
  const auto type = parse_enum_type_specifier(parser);
  const bool has_enumerator_list = match(parser.tokens, Punct::LBrace);
  if (!name && has_enumerator_list) return parse_untagged_definition(parser, keyword_site, type);
  else if (!name) throw missing_syntax(ParseErrorCode::ExpectedLeftBrace, parser.tokens);
  else if (!has_enumerator_list && !type) return parse_tag_reference(parser, keyword_site, *name);

  const auto declared = declare_enum_tag(parser.ctx, parser.symbols, keyword_site, *name, type);
  EnumType *const enumeration = std::get<EnumType *>(declared.type);
  // An enumeration with a fixed underlying type is complete without an enumerator list (C23 6.7.2.3p6).
  if (!has_enumerator_list) return TagSpecifier{enumeration, TagUse::Declaration};
  else
    return parse_tag_definition(
        parser.ctx, parser.symbols, declared, *name, [&] { return parse_enumerator_list(parser, *enumeration); },
        [&](const auto &constants) {
          if (enumeration->is_defined()) check_redefinition(*enumeration, constants, *name, declared.site);
          else define_enumeration(parser.ctx, parser.symbols, *enumeration, constants, keyword_site);
        });
}

} // namespace pepp::tc::c
