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
#include <array>
#include <functional>
#include <span>
#include <variant>
#include <vector>
#include "core/langs/c/ast/constant_expression.hpp"
#include "core/langs/c/ast/constant_initializer.hpp"
#include "core/langs/c/parse/conversion.hpp"
#include "core/langs/c/parse/expression_assignment.hpp"
#include "core/langs/c/parse/expression_conditional.hpp"
#include "core/langs/c/parse/string_run.hpp"
#include "core/langs/c/types/builtin.hpp"
#include "core/langs/c/types/composite.hpp"
#include "core/langs/c/types/layout.hpp"
#include "core/math/bitmanip/copy.hpp"
#include "core/math/bitmanip/strings.hpp"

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

// Returns true if the type is compatible with wchar_t, char16_t or char32_t (C23 6.7.10p16).
bool is_wide_char_compatible(TypeRef type, CompileContext &ctx) {
  const auto &builtins = ctx.builtin_types();
  const std::array wide_types{builtins.wchar_type(), builtins.char16_type(), builtins.char32_type()};
  return std::ranges::any_of(
      wide_types, [&](const BuiltinType *wide) { return are_compatible(type, wide, ctx.types(), builtins); });
}

// Returns true if the string literals ahead form a whole initializer of a character or wide character array, ending
// before a ',' or '}'.
bool next_is_string_initializer(ParserTokens &tokens, CompileContext &ctx, const ArrayType &array) {
  const auto element = array.element.type;
  if (!(is_character(element) || is_wide_char_compatible(element, ctx)) || !next_is_string(tokens)) return false;
  ParserTokens::Savepoint lookahead(tokens);
  read_string_literals(tokens, ctx);
  const bool ends_initializer = next_is(tokens, Punct::Comma) || next_is(tokens, Punct::RCurly);
  lookahead.rollback();
  return ends_initializer;
}

// Returns the error for a mismatch between a literal's code units and an array's element type.
ParseErrorCode string_mismatch_code(TypeRef element, TypeRef unit, CompileContext &ctx) {
  using enum ParseErrorCode;
  const bool is_wide = is_wide_char_compatible(element, ctx);
  if (is_character(unit)) return is_wide ? NarrowStringIntoWideChar : ArrayInitializerNotList;
  else if (is_character(element)) return WideStringIntoChar;
  else return is_wide ? IncompatibleWideStringIntoWideChar : ArrayInitializerNotList;
}

// Returns the elements initialized by a string literal, one constant per code unit, up to the array's bound or the
// literal's end.
InitializerList string_elements(const Expression &string, CompileContext &ctx) {
  const auto &array = *std::get<const ArrayType *>(string.type.type);
  const auto bytes = std::get<StringLiteral>(string.node).bytes;
  const auto size = object_layout(array.element.type, ctx.layout())->size;
  const auto order = byte_order_of(ctx.layout());
  std::vector<InitializerElement> elements;
  for (u64 index = 0; index < *array.count && index * size < bytes.size(); ++index) {
    const auto unit = bits::as_u8_span(bytes).subspan(index * size, size);
    const IntegerConstant value{bits::memcpy_endian<u64>(unit, order)};
    elements.push_back({index, Expression{{array.element.type, {}}, ValueCategory::RValue, string.site, value}});
  }
  return copy_list(elements, ctx);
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
// Returns the subarray's elements after the enclosing list's initializers overwrite its earlier ones. An earlier string
// literal supplies one element per code unit.
std::expected<Initializer, ParseError> read_subarray(ParserTokens &tokens, CompileContext &ctx,
                                                     ScopedSymbolTable &symbols, const ArrayType &array,
                                                     std::span<const u64> subscripts, StorageDuration duration,
                                                     const Initializer &previous) {
  const auto *string = std::get_if<Expression>(&previous);
  const auto list = string ? string_elements(*string, ctx) : std::get<InitializerList>(previous);
  std::vector<InitializerElement> elements(list.elements.begin(), list.elements.end());
  if (const auto read = read_subobjects(tokens, ctx, symbols, array, subscripts, duration, elements); !read)
    return std::unexpected(read.error());
  else return copy_list(elements, ctx);
}

// Returns the converted value of an initializer expression: a string literal for an array, a scalar's value otherwise.
std::expected<Expression, ParseError> convert_expression_initializer(const Expression &value, QualifiedType type,
                                                                     StorageDuration duration, const Token &token,
                                                                     CompileContext &ctx) {
  if (is_array(type.type)) return convert_string_initializer(value, type, token, ctx);
  else return convert_scalar_initializer(value, type, duration, token, ctx);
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
  // elements (C23 6.7.10p20, p21). A string literal initializes the whole array unless a designator selects one of its
  // elements (C23 6.7.10p15, p16).
  if (!subscripts.empty() ||
      (array && !next_is(tokens, Punct::LCurly) && !next_is_string_initializer(tokens, ctx, **array)))
    return read_subarray(tokens, ctx, symbols, **array, subscripts, duration, previous);
  else if (next_is(tokens, Punct::LCurly)) return read_braced_initializer(tokens, ctx, symbols, type, duration);
  else if (const auto expression = read_assignment_expression(tokens, ctx, symbols); !expression)
    return std::unexpected(expression.error());
  else return convert_expression_initializer(*expression, type, duration, start, ctx);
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

// <assignment-expression> (C23 6.5.16)
// Returns the unconverted expression of a scalar's or string literal's braced initializer. The '{' must already be
// consumed. The separator and '}' stay unconsumed.
std::expected<Expression, ParseError> read_braced_value(ParserTokens &tokens, CompileContext &ctx,
                                                        ScopedSymbolTable &symbols) {
  // A scalar has no subobject, so reject any designator (C23 6.7.10p7, p8).
  if (const auto designation = read_designation(tokens, ctx, symbols, TypeRef{}); !designation)
    return std::unexpected(designation.error());
  // A scalar takes at most one pair of braces (C23 6.7.10p12).
  else if (next_is(tokens, Punct::LCurly))
    return std::unexpected(ParseError{ParseErrorCode::TooManyBracesAroundScalar, tokens.peek()});
  else return read_assignment_expression(tokens, ctx, symbols);
}

// Reject an excess initializer (C23 6.7.10p3), then read the '}'. The excess initializer's error quotes the given text
// (i.e., array or scalar).
std::expected<void, ParseError> read_closing_brace(ParserTokens &tokens, std::string_view quoted_text) {
  if (match_separator(tokens))
    return std::unexpected(
        ParseError{.code = ParseErrorCode::ExcessInitializers, .site = tokens.peek(), .quoted_text = quoted_text});
  else if (const auto closed = read_punct(tokens, Punct::RCurly); !closed) return std::unexpected(closed.error());
  else return {};
}

// '{' <assignment-expression> [','] '}' (C23 6.7.10)
// Returns a scalar's converted value, or a string literal with the array's type. Callers must consume the '{' first.
// The separator and '}' stay unconsumed.
std::expected<Initializer, ParseError> read_braced_expression(ParserTokens &tokens, CompileContext &ctx,
                                                              ScopedSymbolTable &symbols, QualifiedType type,
                                                              StorageDuration duration) {
  const Token &start = tokens.peek();
  if (const auto value = read_braced_value(tokens, ctx, symbols); !value) return std::unexpected(value.error());
  else return convert_expression_initializer(*value, type, duration, start, ctx);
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

std::expected<Expression, ParseError> convert_string_initializer(const Expression &value, QualifiedType type,
                                                                 const Token &token, CompileContext &ctx) {
  const auto &array = *std::get<const ArrayType *>(type.type);
  const auto &operand = ignore_parens(value);
  if (!std::holds_alternative<StringLiteral>(operand.node))
    return std::unexpected(ParseError{ParseErrorCode::ArrayInitializerNotList, token});
  const auto &literal_type = *std::get<const ArrayType *>(operand.type.type);
  const auto element = array.element.type;
  const auto unit = literal_type.element.type;
  if (!(is_character(element) && is_character(unit)) &&
      !are_compatible(element, unit, ctx.types(), ctx.builtin_types()))
    return std::unexpected(ParseError{string_mismatch_code(element, unit, ctx), token});
  // The terminating null needs no room in the array (C23 6.7.10p15, p16).
  else if (array.count && *literal_type.count - 1 > *array.count)
    return std::unexpected(ParseError{ParseErrorCode::InitializerStringTooLong, token});
  Expression result = operand;
  // The array's element type is complete, so array_of always succeeds.
  result.type = array.count ? type : QualifiedType{*ctx.types().array_of(array.element, literal_type.count), {}};
  return result;
}

std::expected<Expression, ParseError> read_braced_scalar(ParserTokens &tokens, CompileContext &ctx,
                                                         ScopedSymbolTable &symbols) {
  tokens.advance();
  const auto value = read_braced_value(tokens, ctx, symbols);
  if (!value) return value;
  else if (const auto closed = read_closing_brace(tokens, "scalar"); !closed) return std::unexpected(closed.error());
  else return value;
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
  // A string literal in braces initializes the whole array (C23 6.7.10p15, p16).
  const bool is_list = array && !next_is_string_initializer(tokens, ctx, **array);
  const auto initializer = is_list ? read_initializer_list(tokens, ctx, symbols, **array, duration)
                                   : read_braced_expression(tokens, ctx, symbols, type, duration);
  if (!initializer) return initializer;
  else if (const auto closed = read_closing_brace(tokens, array ? "array" : "scalar"); !closed)
    return std::unexpected(closed.error());
  else return initializer;
}

} // namespace pepp::tc::c
