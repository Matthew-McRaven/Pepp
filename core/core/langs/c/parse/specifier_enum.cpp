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
#include <stdexcept>
#include "core/langs/c/ast/constant_expression.hpp"
#include "core/langs/c/context.hpp"
#include "core/langs/c/parse/expression_conditional.hpp"
#include "core/langs/c/parse/tag.hpp"
#include "core/langs/c/types/builtin.hpp"
#include "core/langs/c/types/integer_value.hpp"
#include "core/math/bitmanip/log2.hpp"
#include "core/math/bitmanip/mask.hpp"

namespace pepp::tc::c {

namespace {

// A partly read enumerator list.
struct EnumeratorList {
  // The value of the next enumerator if it has no '='.
  i64 next_value = 0;
  // The width in bits of the most negative value, sign bit included. 0 if no value is negative.
  u16 negative_bits = 0;
  // The width in bits of the largest nonnegative value. 0 if no value is above 0.
  u16 positive_bits = 0;
};

// ['=' <constant-expression>] (C23 6.7.2.2)
// Return the value after a '=', or else the next value. Reject a value outside int, though C23 allows one.
std::expected<i64, ParseError> read_enumerator_value(ParserTokens &tokens, CompileContext &ctx,
                                                     ScopedSymbolTable &symbols, const Token &name, i64 next_value) {
  if (!match(tokens, Punct::Eq)) {
    // The previous value fit int, so only the upper bound needs a test.
    if (next_value > static_cast<i64>(bits::max_signed(ctx.layout().int_t.size)))
      return std::unexpected(error_at(ParseErrorCode::EnumValueNotInt, name));
    else return next_value;
  }
  const auto expression = read_conditional_expression(tokens, ctx, symbols);
  if (!expression) return std::unexpected(expression.error());
  // The expression must be an integer constant expression (C23 6.7.2.2p4).
  const auto value = evaluate_integer_constant(*expression);
  if (!value) return std::unexpected(to_parse_error(value.error()));
  else if (!fits(*value, ctx.builtin_types().get(IntKind::Int)))
    return std::unexpected(
        ParseError{.code = ParseErrorCode::EnumValueNotInt, .site = expression->site, .quoted_text = name.text});
  else return as_signed(*value);
}

// <enumerator> ::= <enumeration-constant> ['=' <constant-expression>] (C23 6.7.2.2)
// Declare the enumeration constant, and update the list's next value and bit widths.
std::expected<void, ParseError> read_enumerator(ParserTokens &tokens, CompileContext &ctx, ScopedSymbolTable &symbols,
                                                EnumeratorList &list) {
  const auto name = read_name(tokens, ctx);
  if (!name) return std::unexpected(name.error());
  const auto value = read_enumerator_value(tokens, ctx, symbols, *name, list.next_value);
  if (!value) return std::unexpected(value.error());

  // The constant has type int, since its value fits int (C23 6.7.2.2p11).
  // Its scope begins after its enumerator (C23 6.2.1p7).
  const u64 pattern = static_cast<u64>(*value) & bits::mask(ctx.layout().int_t.size);
  const EnumerationConstantName constant{{ctx.builtin_types().get(IntKind::Int), {}}, *name, pattern};
  if (const auto declared = declare_identifier(symbols, *name, constant, ctx); !declared) return declared;

  if (*value < 0) list.negative_bits = std::max<u16>(list.negative_bits, bits::signed_bitcount(*value));
  else list.positive_bits = std::max<u16>(list.positive_bits, bits::unsigned_bitcount(*value));
  list.next_value = *value + 1;
  return {};
}

// '{' <enumerator-list> [','] '}' (C23 6.7.2.2)
// Read the enumerators and complete the enumeration, consuming through the '}'. Callers must consume the '{' first.
std::expected<void, ParseError> read_enumerators(ParserTokens &tokens, CompileContext &ctx, ScopedSymbolTable &symbols,
                                                 EnumType &enumeration) {
  EnumeratorList list;
  do {
    if (const auto enumerator = read_enumerator(tokens, ctx, symbols, list); !enumerator) return enumerator;
  } while (match(tokens, Punct::Comma) && !next_is(tokens, Punct::RCurly));
  if (const auto closed = read_punct(tokens, Punct::RCurly, ParseErrorCode::ExpectedRightBrace); !closed) return closed;
  // Completion cannot fail, since every value fits int.
  else if (!ctx.types().complete_enum(enumeration, list.negative_bits, list.positive_bits, ctx.builtin_types()))
    throw std::logic_error("enum: no integer type holds values that fit int");
  else return {};
}

// 'enum' '{' <enumerator-list> [','] '}' (C23 6.7.2.2)
// Return a new, distinct enumerated type (C23 6.7.2.3p9). Callers must consume the '{' first.
std::expected<EnumSpecifier, ParseError> read_untagged_definition(ParserTokens &tokens, CompileContext &ctx,
                                                                  ScopedSymbolTable &symbols) {
  EnumType *type = ctx.types().make_enum({}, nullptr);
  if (const auto read = read_enumerators(tokens, ctx, symbols, *type); !read) return std::unexpected(read.error());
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
  const auto read = read_enumerators(tokens, ctx, symbols, *type);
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
  if (match(tokens, Punct::LCurly)) return read_untagged_definition(tokens, ctx, symbols);
  const auto name = read_name(tokens, ctx);
  if (!name) return std::unexpected(name.error());
  else if (match(tokens, Punct::LCurly)) return read_tag_definition(tokens, ctx, symbols, keyword_site, *name);
  else return read_tag_reference(ctx, symbols, keyword_site, *name);
}

} // namespace pepp::tc::c
