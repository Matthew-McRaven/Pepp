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
#include <algorithm>
#include <functional>
#include <span>
#include <variant>
#include <vector>
#include "core/langs/c/ast/constant_expression.hpp"
#include "core/langs/c/ast/constant_initializer.hpp"
#include "core/langs/c/parse/conversion.hpp"
#include "core/langs/c/parse/expression_assignment.hpp"
#include "core/langs/c/parse/expression_conditional.hpp"
#include "core/langs/c/types/arithmetic.hpp"
#include "core/langs/c/types/layout.hpp"

namespace pepp::tc::c {

namespace {

// Returns true if the next token starts a designator (C23 6.7.10p1).
bool next_is_designator(ParserTokens &tokens) { return next_is(tokens, Punct::LBrack) || next_is(tokens, Punct::Dot); }

// If the next ',' is followed by a list item satisfying the predicate, consume the ',' and return true. Otherwise
// consume nothing.
template <class Test> bool match_separator_if(ParserTokens &tokens, Test test) {
  ParserTokens::Savepoint lookahead(tokens);
  if (match_separator(tokens) && test(tokens)) return true;
  lookahead.rollback();
  return false;
}

// Returns the value stored at a subscript, inserting an empty list in subscript order when no element has that
// subscript. Callers must pass elements sorted by subscript.
Initializer &find_or_add_element(std::vector<InitializerElement> &elements, u64 index) {
  auto at = std::ranges::lower_bound(elements, index, {}, &InitializerElement::index);
  if (at == elements.end() || at->index != index) at = elements.insert(at, {index, InitializerList{}});
  return at->value;
}

InitializerList copy_list(std::span<const InitializerElement> elements, CompileContext &ctx) {
  return InitializerList{ctx.long_arena().copy_array(elements)};
}

// <constant-expression> ']' (C23 6.7.10)
// Returns a nonnegative subscript below the array's bound, or below SIZE_MAX for an array of unknown size. Callers must
// consume the '[' first.
std::expected<u64, ParseError> read_array_designator(ParserTokens &tokens, CompileContext &ctx,
                                                     ScopedSymbolTable &symbols, const ArrayType &array) {
  const auto expression = read_conditional_expression(tokens, ctx, symbols);
  if (!expression) return std::unexpected(expression.error());
  // A subscript must be an integer constant expression (C23 6.7.10p7).
  const auto value = evaluate_integer_constant(*expression);
  if (!value) return std::unexpected(to_parse_error(value.error()));
  else if (is_negative(*value))
    return std::unexpected(ParseError{ParseErrorCode::ArrayDesignatorNegative, expression->site});
  else if (array.count && value->bits >= *array.count)
    return std::unexpected(ParseError{ParseErrorCode::ArrayDesignatorTooLarge, expression->site});
  // An array of unknown size takes any nonnegative subscript (C23 6.7.10p7), but the resulting bound must fit in
  // size_t.
  else if (value->bits >= size_max(ctx.layout()))
    return std::unexpected(ParseError{ParseErrorCode::ArrayTooLarge, expression->site});
  // Reject a GNU array range designator ('[' <constant-expression> '...' <constant-expression> ']'), which is
  // unsupported.
  else if (next_is(tokens, Punct::Dot3))
    return std::unexpected(ParseError{ParseErrorCode::UnsupportedInitializer, tokens.peek()});
  else if (const auto closed = read_punct(tokens, Punct::RBrack); !closed) return std::unexpected(closed.error());
  else return value->bits;
}

// <designation> ::= <designator-list> '=' (C23 6.7.10p1)
// Returns the subscripts, outermost first, from an object of the given type to the designated subobject, and consumes
// the '=' after them. Returns none if no '[' is next.
std::expected<std::vector<u64>, ParseError> read_designation(ParserTokens &tokens, CompileContext &ctx,
                                                             ScopedSymbolTable &symbols, TypeRef type) {
  std::vector<u64> subscripts;
  while (next_is(tokens, Punct::LBrack)) {
    const Token &bracket = tokens.advance();
    const auto *array = std::get_if<const ArrayType *>(&type);
    // A '[' designator needs an array as its current object (C23 6.7.10p7).
    if (!array) return std::unexpected(ParseError{ParseErrorCode::DesignatorForScalar, bracket});
    const auto subscript = read_array_designator(tokens, ctx, symbols, **array);
    if (!subscript) return std::unexpected(subscript.error());
    subscripts.push_back(*subscript);
    type = (*array)->element.type;
  }
  // Reject a '.' designator, which is unsupported.
  if (next_is(tokens, Punct::Dot))
    return std::unexpected(ParseError{ParseErrorCode::UnsupportedInitializer, tokens.peek()});
  else if (!subscripts.empty() && !match(tokens, Punct::Eq))
    return std::unexpected(missing_syntax(ParseErrorCode::ExpectedEqualOrDesignator, tokens));
  else return subscripts;
}

std::expected<void, ParseError> read_subobjects(ParserTokens &tokens, CompileContext &ctx, ScopedSymbolTable &symbols,
                                                const ArrayType &array, std::span<const u64> subscripts,
                                                StorageDuration duration, std::vector<InitializerElement> &elements);

// <initializer> (',' <initializer>)* (C23 6.7.10)
// Returns the subarray's earlier elements, updated with the initializers read from the enclosing list.
std::expected<Initializer, ParseError> read_subarray(ParserTokens &tokens, CompileContext &ctx,
                                                     ScopedSymbolTable &symbols, const ArrayType &array,
                                                     std::span<const u64> subscripts, StorageDuration duration,
                                                     InitializerList previous) {
  std::vector<InitializerElement> elements(previous.elements.begin(), previous.elements.end());
  if (const auto read = read_subobjects(tokens, ctx, symbols, array, subscripts, duration, elements); !read)
    return std::unexpected(read.error());
  else return copy_list(elements, ctx);
}

// <initializer> ::= <assignment-expression> | <braced-initializer> (C23 6.7.10)
// Returns the element's new value after reading an initializer into it or into a designated subobject of it.
std::expected<Initializer, ParseError> read_element(ParserTokens &tokens, CompileContext &ctx,
                                                    ScopedSymbolTable &symbols, QualifiedType type,
                                                    std::span<const u64> subscripts, StorageDuration duration,
                                                    const Initializer &previous) {
  const auto *array = std::get_if<const ArrayType *>(&type.type);
  const Token &start = tokens.peek();
  // A designation or omitted braces initialize part of a subarray from the enclosing list, so start from its earlier
  // elements (C23 6.7.10p20, p21).
  if (!subscripts.empty() || (array && !next_is(tokens, Punct::LCurly)))
    return read_subarray(tokens, ctx, symbols, **array, subscripts, duration, std::get<InitializerList>(previous));
  else if (next_is(tokens, Punct::LCurly)) return read_braced_initializer(tokens, ctx, symbols, type, duration);
  else if (const auto expression = read_assignment_expression(tokens, ctx, symbols); !expression)
    return std::unexpected(expression.error());
  // A string literal may initialize a character array (C23 6.7.10p15, p16), which is unsupported.
  else if (is_integer(type.type) && std::holds_alternative<StringLiteral>(ignore_parens(*expression).node))
    return std::unexpected(ParseError{ParseErrorCode::UnsupportedInitializer, start});
  else return convert_scalar_initializer(*expression, type, duration, start, ctx);
}

// <initializer> (',' <initializer>)* (C23 6.7.10)
// Reads into the array's elements in subscript order (C23 6.7.10p18), from the designated subobject, or from element 0
// if there are no subscripts. Stops when a sized array is full, when no ',' follows, or before a ',' that precedes a
// designator or the '}'.
std::expected<void, ParseError> read_subobjects(ParserTokens &tokens, CompileContext &ctx, ScopedSymbolTable &symbols,
                                                const ArrayType &array, std::span<const u64> subscripts,
                                                StorageDuration duration, std::vector<InitializerElement> &elements) {
  u64 index = subscripts.empty() ? 0 : subscripts.front();
  auto inner_subscripts = subscripts.empty() ? subscripts : subscripts.subspan(1);
  const u64 limit = array.count.value_or(size_max(ctx.layout()));
  do {
    auto &value = find_or_add_element(elements, index++);
    const auto read = read_element(tokens, ctx, symbols, array.element, inner_subscripts, duration, value);
    if (!read) return std::unexpected(read.error());
    else value = *read;
    inner_subscripts = {};
  } while (index < limit && match_separator_if(tokens, std::not_fn(next_is_designator)));
  return {};
}

// <initializer-list> ::= [<designation>] <initializer> (',' [<designation>] <initializer>)* (C23 6.7.10)
// Returns the initialized elements of a brace-enclosed list, whose current object is the array. Callers must consume
// the '{' first. A trailing ',', the '}' and any excess initializers stay unconsumed.
std::expected<Initializer, ParseError> read_initializer_list(ParserTokens &tokens, CompileContext &ctx,
                                                             ScopedSymbolTable &symbols, const ArrayType &array,
                                                             StorageDuration duration) {
  std::vector<InitializerElement> elements;
  do {
    const auto subscripts = read_designation(tokens, ctx, symbols, &array);
    if (!subscripts) return std::unexpected(subscripts.error());
    else if (const auto read = read_subobjects(tokens, ctx, symbols, array, *subscripts, duration, elements); !read)
      return std::unexpected(read.error());
  } while (match_separator_if(tokens, next_is_designator));
  return copy_list(elements, ctx);
}

// '{' <assignment-expression> [','] '}' (C23 6.7.10)
// Returns the converted expression. The caller must have read the '{', and the separator and '}' stay unconsumed.
std::expected<Initializer, ParseError> read_braced_scalar(ParserTokens &tokens, CompileContext &ctx,
                                                          ScopedSymbolTable &symbols, QualifiedType type,
                                                          StorageDuration duration) {
  // A scalar has no subobject, so reject any designator (C23 6.7.10p7, p8).
  if (const auto designation = read_designation(tokens, ctx, symbols, type.type); !designation)
    return std::unexpected(designation.error());
  // A scalar takes at most one pair of braces (C23 6.7.10p12).
  else if (next_is(tokens, Punct::LCurly))
    return std::unexpected(ParseError{ParseErrorCode::TooManyBracesAroundScalar, tokens.peek()});
  const Token &start = tokens.peek();
  if (const auto value = read_assignment_expression(tokens, ctx, symbols); !value)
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
