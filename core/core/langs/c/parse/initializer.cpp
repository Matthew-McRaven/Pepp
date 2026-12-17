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
#include "core/langs/c/parse/initializer.hpp"
#include <span>
#include <variant>
#include <vector>
#include "core/langs/c/ast/constant_initializer.hpp"
#include "core/langs/c/parse/conversion.hpp"
#include "core/langs/c/parse/expression_assignment.hpp"
#include "core/langs/c/types/arithmetic.hpp"

namespace pepp::tc::c {

namespace {

// <initializer> ::= <assignment-expression> (C23 6.7.10)
// Returns the assignment expression of one initializer in a list. Rejects a designation, since designations are
// unsupported.
std::expected<Expression, ParseError> read_initializer_expression(ParserTokens &tokens, CompileContext &ctx,
                                                                  ScopedSymbolTable &symbols) {
  if (next_is(tokens, Punct::LBrack) || next_is(tokens, Punct::Dot))
    return std::unexpected(ParseError{ParseErrorCode::UnsupportedInitializer, tokens.peek()});
  else return read_assignment_expression(tokens, ctx, symbols);
}

std::expected<Initializer, ParseError> read_initializer_list(ParserTokens &tokens, CompileContext &ctx,
                                                             ScopedSymbolTable &symbols, const ArrayType &array,
                                                             StorageDuration duration);

// <initializer> ::= <assignment-expression> | <braced-initializer> (C23 6.7.10)
// Returns the initializer of an array element. A subarray with omitted braces takes its elements from the enclosing
// list (C23 6.7.10p21).
std::expected<Initializer, ParseError> read_element(ParserTokens &tokens, CompileContext &ctx,
                                                    ScopedSymbolTable &symbols, QualifiedType type,
                                                    StorageDuration duration) {
  const Token &start = tokens.peek();
  if (next_is(tokens, Punct::LCurly)) return read_braced_initializer(tokens, ctx, symbols, type, duration);
  else if (const auto *array = std::get_if<const ArrayType *>(&type.type))
    return read_initializer_list(tokens, ctx, symbols, **array, duration);
  else if (const auto value = read_initializer_expression(tokens, ctx, symbols); !value)
    return std::unexpected(value.error());
  // A string literal may initialize a character array (C23 6.7.10p15, p16), which is unsupported.
  else if (is_integer(type.type) && std::holds_alternative<StringLiteral>(ignore_parens(*value).node))
    return std::unexpected(ParseError{ParseErrorCode::UnsupportedInitializer, start});
  else return convert_scalar_initializer(*value, type, duration, start, ctx);
}

// <initializer-list> ::= <initializer> (',' <initializer>)* (C23 6.7.10)
// Returns initializers for the array's elements from subscript 0, until the list ends or a sized array is full (C23
// 6.7.10p18, p21).
std::expected<Initializer, ParseError> read_initializer_list(ParserTokens &tokens, CompileContext &ctx,
                                                             ScopedSymbolTable &symbols, const ArrayType &array,
                                                             StorageDuration duration) {
  std::vector<InitializerElement> elements;
  u64 index = 0;
  do {
    const auto value = read_element(tokens, ctx, symbols, array.element, duration);
    if (!value) return std::unexpected(value.error());
    elements.push_back({index++, *value});
  } while ((!array.count || index < *array.count) && match_separator(tokens));
  return InitializerList{ctx.long_arena().copy_array(std::span<const InitializerElement>(elements))};
}

// '{' <assignment-expression> [','] '}' (C23 6.7.10)
// Returns the converted expression. The caller must have read the '{', and the separator and '}' stay unconsumed.
std::expected<Initializer, ParseError> read_braced_scalar(ParserTokens &tokens, CompileContext &ctx,
                                                          ScopedSymbolTable &symbols, QualifiedType type,
                                                          StorageDuration duration) {
  // A scalar takes at most one pair of braces (C23 6.7.10p12).
  if (next_is(tokens, Punct::LCurly))
    return std::unexpected(ParseError{ParseErrorCode::TooManyBracesAroundScalar, tokens.peek()});
  const Token &start = tokens.peek();
  if (const auto value = read_initializer_expression(tokens, ctx, symbols); !value)
    return std::unexpected(value.error());
  else return convert_scalar_initializer(*value, type, duration, start, ctx);
}

} // namespace

std::expected<Expression, ParseError> convert_scalar_initializer(const Expression &value, QualifiedType type,
                                                                 StorageDuration duration, const Token &token,
                                                                 CompileContext &ctx) {
  const auto converted = convert_for_assignment(value, type, ctx);
  if (!converted) return std::unexpected(ParseError{ParseErrorCode::InvalidAssignment, token});
  else if (duration == StorageDuration::Automatic) return *converted;
  else if (const auto constant = check_constant_initializer(*converted); !constant)
    return std::unexpected(to_parse_error(constant.error()));
  else return *converted;
}

std::expected<Initializer, ParseError> read_braced_initializer(ParserTokens &tokens, CompileContext &ctx,
                                                               ScopedSymbolTable &symbols, QualifiedType type,
                                                               StorageDuration duration) {
  const Token &brace = tokens.advance();
  if (match(tokens, Punct::RCurly)) {
    if (ctx.options().std >= CStd::C23) return InitializerList{};
    else return std::unexpected(ParseError{ParseErrorCode::EmptyInitializerRequiresC23, brace});
  }
  const auto *array = std::get_if<const ArrayType *>(&type.type);
  const auto initializer = array ? read_initializer_list(tokens, ctx, symbols, **array, duration)
                                 : read_braced_scalar(tokens, ctx, symbols, type, duration);
  if (!initializer) return initializer;
  // Reject excess elements (C23 6.7.10p3).
  else if (match_separator(tokens))
    return std::unexpected(ParseError{
        .code = ParseErrorCode::ExcessInitializers, .site = tokens.peek(), .quoted_text = array ? "array" : "scalar"});
  else if (const auto closed = read_punct(tokens, Punct::RCurly); !closed) return std::unexpected(closed.error());
  else return initializer;
}

} // namespace pepp::tc::c
