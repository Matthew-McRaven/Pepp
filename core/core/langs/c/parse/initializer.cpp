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
#include <optional>
#include <span>
#include <utility>
#include <variant>
#include <vector>
#include "core/langs/c/ast/constant_expression.hpp"
#include "core/langs/c/ast/constant_initializer.hpp"
#include "core/langs/c/parse/conversion.hpp"
#include "core/langs/c/parse/expression_assignment.hpp"
#include "core/langs/c/parse/expression_conditional.hpp"
#include "core/langs/c/parse/string_run.hpp"
#include "core/langs/c/parse/type_derivation.hpp"
#include "core/langs/c/types/builtin.hpp"
#include "core/langs/c/types/composite.hpp"
#include "core/langs/c/types/integer_value.hpp"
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

// Returns the type of the subobject at an index in the current object, which is an array, structure or union (C23
// 6.7.10p18).
QualifiedType subobject_type(TypeRef object, u64 index) {
  if (const auto *array = std::get_if<const ArrayType *>(&object)) return (*array)->element;
  else return std::get<const RecordType *>(object)->members()[index].type;
}

// Returns the index of the next subobject in initialization order (C23 6.7.10p18), or none after the last. A union has
// no next member, since initialization continues in the object containing it.
std::optional<u64> next_subobject(TypeRef object, u64 index, CompileContext &ctx) {
  if (const auto *array = std::get_if<const ArrayType *>(&object)) {
    const bool has_next = index + 1 < (*array)->count.value_or(size_max(ctx.layout()));
    return has_next ? std::optional<u64>{index + 1} : std::nullopt;
  } else if (is_union(object)) return std::nullopt;
  else return next_initializable_member(std::get<const RecordType *>(object)->members(), index + 1);
}

// Returns the word in Clang's excess-elements diagnostic for the initialized object.
std::string_view initializer_kind(TypeRef type) {
  if (is_array(type)) return "array";
  else if (is_record(type)) return is_union(type) ? "union" : "struct";
  else return "scalar";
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

// Returns true if a string literal can initialize an array of this element type (C23 6.7.10p15, p16).
bool is_string_element(TypeRef type, CompileContext &ctx) {
  return is_character(type) || is_wide_char_compatible(type, ctx);
}

// Returns true if the string literals ahead form a whole initializer of a character or wide character array, ending
// before a ',' or '}'.
bool next_is_string_initializer(ParserTokens &tokens, CompileContext &ctx, const ArrayType &array) {
  if (!is_string_element(array.element.type, ctx) || !next_is_string(tokens)) return false;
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

// Returns the code units of a string literal, up to the array's bound or the end of its text.
std::vector<u64> string_code_units(const Expression &string, CompileContext &ctx) {
  const auto &array = *std::get<const ArrayType *>(string.type.type);
  const auto bytes = std::get<StringLiteral>(string.node).bytes;
  const auto size = object_layout(array.element.type, ctx.layout())->size;
  const auto order = byte_order_of(ctx.layout());
  std::vector<u64> units;
  for (u64 index = 0; index < *array.count && index * size < bytes.size(); ++index)
    units.push_back(bits::memcpy_endian<u64>(bits::as_u8_span(bytes).subspan(index * size, size), order));
  return units;
}

// Returns the elements initialized by a string literal, one constant per code unit, up to the array's bound or the end
// of its text.
InitializerList string_elements(const Expression &string, CompileContext &ctx) {
  const auto &array = *std::get<const ArrayType *>(string.type.type);
  const auto units = string_code_units(string, ctx);
  std::vector<InitializerElement> elements;
  for (u64 index = 0; index < units.size(); ++index)
    elements.push_back(
        {index,
         Expression{{array.element.type, {}}, ValueCategory::RValue, string.site, IntegerConstant{units[index]}}});
  return copy_list(elements, ctx);
}

// Returns an error for the first code unit of the string literal outside the range of the initialized array's element
// type (C23 6.7.1p5).
std::expected<void, ParseError> check_string_units(const Expression &string, CompileContext &ctx) {
  const auto &array = *std::get<const ArrayType *>(string.type.type);
  const auto unit = std::get<StringLiteral>(string.node).unit;
  const bool all_fit = std::ranges::all_of(
      string_code_units(string, ctx), [&](u64 value) { return fits(IntegerValue{value, unit}, array.element.type); });
  if (all_fit) return {};
  else return std::unexpected(ParseError{.code = ParseErrorCode::ConstexprNotRepresentable, .site = string.site});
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

// Appends the indexes leading to the member with the name, outermost first, and returns its type, or none if the record
// has no such member.
std::optional<QualifiedType> append_member_indexes(const RecordType &record, IdentID name, std::vector<u64> &indexes) {
  const Member *member = find_member(record, name);
  if (!member) return std::nullopt;
  indexes.push_back(member_index(record, *member));
  if (member->name == name) return member->type;
  else return append_member_indexes(*std::get<const RecordType *>(member->type.type), name, indexes);
}

// '.' <identifier> (C23 6.7.10p1)
// Appends the indexes leading to a member of the current structure or union (C23 6.7.10p8), and returns its type.
// Callers must consume the '.' first.
std::expected<QualifiedType, ParseError> read_member_designator(ParserTokens &tokens, CompileContext &ctx,
                                                                TypeRef object, const Token &dot,
                                                                std::vector<u64> &indexes) {
  const auto *record = std::get_if<const RecordType *>(&object);
  if (!record) return std::unexpected(ParseError{ParseErrorCode::FieldNameNotInRecord, dot});
  const auto name = read_name(tokens, ctx);
  if (!name) return std::unexpected(name.error());
  const auto type = append_member_indexes(**record, name->ident_id(), indexes);
  if (!type) return std::unexpected(error_at(ParseErrorCode::UnknownMember, *name));
  else return *type;
}

// <designation> ::= <designator-list> '=' (C23 6.7.10p1)
// Returns the indexes, outermost first, from an object of the given type to the designated subobject, and consumes the
// '=' after them. A '[' gives an array subscript and a '.' gives a member's position. A member inside an anonymous
// structure or union follows the index of that anonymous member. Returns no indexes if no designator is next.
std::expected<std::vector<u64>, ParseError> read_designation(ParserTokens &tokens, CompileContext &ctx,
                                                             ScopedSymbolTable &symbols, TypeRef type) {
  std::vector<u64> indexes;
  while (next_is_designator(tokens)) {
    const Token &opener = tokens.advance();
    const auto *array = std::get_if<const ArrayType *>(&type);
    // A '.' designator needs a structure or union as its current object (C23 6.7.10p8), and a '[' designator needs an
    // array (C23 6.7.10p7).
    if (opener.is_punct(Punct::Dot)) {
      const auto member = read_member_designator(tokens, ctx, type, opener, indexes);
      if (!member) return std::unexpected(member.error());
      type = member->type;
    } else if (!array) return std::unexpected(ParseError{ParseErrorCode::DesignatorForScalar, opener});
    else if (const auto subscript = read_array_designator(tokens, ctx, symbols, **array); !subscript)
      return std::unexpected(subscript.error());
    else {
      indexes.push_back(*subscript);
      type = (*array)->element.type;
    }
  }
  if (!indexes.empty() && !match(tokens, Punct::Eq))
    return std::unexpected(missing_syntax(ParseErrorCode::ExpectedEqualOrDesignator, tokens));
  else return indexes;
}

// An expression read before the type of its subobject is known. A structure or union takes it whole (C23 6.7.10p14),
// or its first member takes it when braces are elided (C23 6.7.10p21).
struct ReadAhead {
  Expression value;
  // Owned by the token buffer.
  const Token *start;
};

std::expected<void, ParseError> read_subobjects(ParserTokens &tokens, CompileContext &ctx, ScopedSymbolTable &symbols,
                                                TypeRef object, std::span<const u64> indexes, StorageDuration duration,
                                                std::vector<InitializerElement> &elements,
                                                std::optional<ReadAhead> &ahead);

// <initializer> (',' <initializer>)* (C23 6.7.10)
// Returns the subaggregate's elements after the enclosing list's initializers overwrite the earlier ones. An earlier
// string literal supplies one element per code unit. Reject an earlier expression of structure or union type, which has
// no elements to overwrite.
std::expected<Initializer, ParseError> read_subaggregate(ParserTokens &tokens, CompileContext &ctx,
                                                         ScopedSymbolTable &symbols, TypeRef object,
                                                         std::span<const u64> indexes, StorageDuration duration,
                                                         const Initializer &previous, std::optional<ReadAhead> &ahead) {
  const auto *expression = std::get_if<Expression>(&previous);
  if (expression && is_record(object))
    return std::unexpected(ParseError{ParseErrorCode::UnsupportedInitializer, ahead ? *ahead->start : tokens.peek()});
  const auto list = expression ? string_elements(*expression, ctx) : std::get<InitializerList>(previous);
  std::vector<InitializerElement> elements(list.elements.begin(), list.elements.end());
  if (const auto read = read_subobjects(tokens, ctx, symbols, object, indexes, duration, elements, ahead); !read)
    return std::unexpected(read.error());
  else return copy_list(elements, ctx);
}

// Returns a string literal retyped to the array's type for an array, and the value converted as simple assignment does
// otherwise.
std::expected<Expression, ParseError> convert_expression_initializer(const Expression &value, QualifiedType type,
                                                                     StorageDuration duration, const Token &token,
                                                                     CompileContext &ctx) {
  if (is_array(type.type)) return convert_string_initializer(value, type, token, ctx);
  else return convert_scalar_initializer(value, type, duration, token, ctx);
}

// <assignment-expression> (C23 6.5.16)
// Returns the next expression and where it starts.
std::expected<ReadAhead, ParseError> read_ahead(ParserTokens &tokens, CompileContext &ctx, ScopedSymbolTable &symbols) {
  const Token &start = tokens.peek();
  if (const auto value = read_assignment_expression(tokens, ctx, symbols); !value)
    return std::unexpected(value.error());
  else return ReadAhead{*value, &start};
}

// Returns true if the expression initializes the whole object. That holds for a scalar, for a string literal given to a
// character or wide character array (C23 6.7.10p15, p16), and for an expression of a compatible type given to a
// structure or union (C23 6.7.10p14).
bool initializes_whole_object(const Expression &value, QualifiedType type, CompileContext &ctx) {
  if (const auto *array = std::get_if<const ArrayType *>(&type.type))
    return is_string_element((*array)->element.type, ctx) &&
           std::holds_alternative<StringLiteral>(ignore_parens(value).node);
  else if (is_record(type.type)) return are_compatible(value.type.type, type.type, ctx.types(), ctx.builtin_types());
  else return true;
}

// <initializer> ::= <assignment-expression> | <braced-initializer> (C23 6.7.10)
// Returns the new value of a subobject after reading an initializer into it or into a designated part of it. Without
// braces, an automatic structure or union takes an expression of compatible type whole (C23 6.7.10p14), and an array
// takes a string literal whole (C23 6.7.10p15, p16). Otherwise the subobject takes as many following initializers as it
// has members or elements (C23 6.7.10p21).
std::expected<Initializer, ParseError> read_element(ParserTokens &tokens, CompileContext &ctx,
                                                    ScopedSymbolTable &symbols, QualifiedType type,
                                                    std::span<const u64> indexes, StorageDuration duration,
                                                    const Initializer &previous, std::optional<ReadAhead> &ahead) {
  const auto *array = std::get_if<const ArrayType *>(&type.type);
  // A designation or omitted braces initialize part of a subaggregate from the enclosing list, so start from its
  // earlier elements (C23 6.7.10p20, p21).
  const auto read_subelements = [&] {
    return read_subaggregate(tokens, ctx, symbols, type.type, indexes, duration, previous, ahead);
  };
  if (!indexes.empty()) return read_subelements();
  else if (!ahead && next_is(tokens, Punct::LCurly))
    return read_braced_initializer(tokens, ctx, symbols, type, duration);
  else if (!ahead && array && !next_is_string_initializer(tokens, ctx, **array)) return read_subelements();
  // Read the expression once, since the type decides whether it initializes the whole subobject or only its first
  // member.
  if (!ahead) {
    auto expression = read_ahead(tokens, ctx, symbols);
    if (!expression) return std::unexpected(expression.error());
    ahead = std::move(*expression);
  }
  if (!initializes_whole_object(ahead->value, type, ctx)) return read_subelements();
  const auto expression = std::exchange(ahead, std::nullopt);
  return convert_expression_initializer(expression->value, type, duration, *expression->start, ctx);
}

// <initializer> (',' <initializer>)* (C23 6.7.10)
// Reads into the subobjects of the array, structure or union in initialization order (C23 6.7.10p18), starting at the
// designated one or at the first. An expression already read ahead initializes the first subobject or its first
// member. Stops after the last subobject, when no ',' follows, or before a ',' followed by a designator or the '}'.
std::expected<void, ParseError> read_subobjects(ParserTokens &tokens, CompileContext &ctx, ScopedSymbolTable &symbols,
                                                TypeRef object, std::span<const u64> indexes, StorageDuration duration,
                                                std::vector<InitializerElement> &elements,
                                                std::optional<ReadAhead> &ahead) {
  std::optional<u64> index = indexes.empty() ? first_subobject(object) : indexes.front();
  auto inner_indexes = indexes.empty() ? indexes : indexes.subspan(1);
  do {
    const auto type = subobject_type(object, *index);
    // A flexible array member takes no initializer (Clang's ext_flexible_array_init).
    if (is_incomplete_array(type.type))
      return std::unexpected(ParseError{ParseErrorCode::FlexibleArrayInitialization, tokens.peek()});
    // A union holds one value at a time, so a designated member replaces the earlier one (C23 6.7.2.1p18).
    if (is_union(object))
      std::erase_if(elements, [&](const InitializerElement &element) { return element.index != *index; });
    auto &value = find_or_add_element(elements, *index);
    const auto read = read_element(tokens, ctx, symbols, type, inner_indexes, duration, value, ahead);
    if (!read) return std::unexpected(read.error());
    else value = *read;
    inner_indexes = {};
    index = next_subobject(object, *index, ctx);
  } while (index && match_separator_if(tokens, std::not_fn(next_is_designator)));
  return {};
}

// <initializer-list> ::= [<designation>] <initializer> (',' [<designation>] <initializer>)* (C23 6.7.10)
// Returns the initialized subobjects of a brace-enclosed list for an array, structure or union. Callers must consume
// the '{' first. A trailing ',', the '}' and any excess initializers stay unconsumed.
std::expected<Initializer, ParseError> read_initializer_list(ParserTokens &tokens, CompileContext &ctx,
                                                             ScopedSymbolTable &symbols, TypeRef object,
                                                             StorageDuration duration) {
  std::vector<InitializerElement> elements;
  std::optional<ReadAhead> ahead;
  do {
    const auto indexes = read_designation(tokens, ctx, symbols, object);
    if (!indexes) return std::unexpected(indexes.error());
    else if (const auto read = read_subobjects(tokens, ctx, symbols, object, *indexes, duration, elements, ahead);
             !read)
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

// Reject an excess initializer (C23 6.7.10p3), then read the '}'. The excess initializer's error quotes the kind of the
// initialized object (i.e., array, struct, union or scalar).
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

std::expected<QualifiedType, ParseError> complete_array_type(const Initializer &initializer, QualifiedType type,
                                                             const Token &start, CompileContext &ctx) {
  u64 bound = 0;
  if (const auto *string = std::get_if<Expression>(&initializer))
    bound = *std::get<const ArrayType *>(string->type.type)->count;
  else if (const auto elements = std::get<InitializerList>(initializer).elements; !elements.empty())
    bound = elements.back().index + 1;
  if (bound == 0) return std::unexpected(ParseError{ParseErrorCode::InvalidArrayBound, start});
  else return derive_array_type(std::get<const ArrayType *>(type.type)->element, bound, start, ctx);
}

std::expected<void, ParseError> check_constexpr_initializer(const Initializer &initializer, QualifiedType type,
                                                            CompileContext &ctx) {
  if (const auto *list = std::get_if<InitializerList>(&initializer)) {
    for (const auto &element : list->elements)
      if (const auto checked =
              check_constexpr_initializer(element.value, subobject_type(type.type, element.index), ctx);
          !checked)
        return checked;
    return {};
  } else if (const auto &expression = std::get<Expression>(initializer); is_array(type.type))
    return check_string_units(expression, ctx);
  else if (const auto checked = evaluate_named_constant_initializer(expression, type.type); !checked)
    return std::unexpected(to_parse_error(checked.error()));
  else return {};
}

namespace {

// Returns zero, which converts to every scalar's default initialization (i.e., 0, 0.0, false or a null pointer).
Expression zero_of(SourceSite site, CompileContext &ctx) {
  return {{ctx.builtin_types().get(IntKind::Int), {}}, ValueCategory::RValue, site, IntegerConstant{0}};
}

} // namespace

std::expected<NamedConstant, ParseError> make_named_constant(const Initializer &initializer, QualifiedType type,
                                                             SourceSite site, CompileContext &ctx) {
  if (is_array(type.type) || is_record(type.type)) {
    if (const auto checked = check_constexpr_initializer(initializer, type, ctx); !checked)
      return std::unexpected(checked.error());
    NamedConstant constant;
    if (is_record(type.type))
      constant.initializer = ctx.long_arena().make<InitializerList>(std::get<InitializerList>(initializer));
    return constant;
  }
  const auto constant = std::holds_alternative<InitializerList>(initializer)
                            ? evaluate_named_constant(zero_of(site, ctx), type.type)
                            : evaluate_named_constant_initializer(std::get<Expression>(initializer), type.type);
  if (!constant) return std::unexpected(to_parse_error(constant.error()));
  else return *constant;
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
  const bool is_list = is_record(type.type) || (array && !next_is_string_initializer(tokens, ctx, **array));
  const auto initializer = is_list ? read_initializer_list(tokens, ctx, symbols, type.type, duration)
                                   : read_braced_expression(tokens, ctx, symbols, type, duration);
  if (!initializer) return initializer;
  else if (const auto closed = read_closing_brace(tokens, initializer_kind(type.type)); !closed)
    return std::unexpected(closed.error());
  else return initializer;
}

} // namespace pepp::tc::c
