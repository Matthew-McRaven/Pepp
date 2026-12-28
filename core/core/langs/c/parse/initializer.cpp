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
#include <iterator>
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
#include "core/langs/c/parse/type_derivation.hpp"
#include "core/langs/c/types/arithmetic.hpp"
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

// Returns the value stored at a subscript, inserting an empty list in subscript order when no element has that
// subscript. Callers must pass elements sorted by subscript.
Initializer &find_or_add_element(std::vector<InitializerElement> &elements, u64 index) {
  auto at = std::ranges::lower_bound(elements, index, {}, &InitializerElement::index);
  if (at == elements.end() || at->index != index) at = elements.insert(at, {index, InitializerList{}});
  return at->value;
}

// Returns the #embed run held by the expression, or null if it holds none.
const EmbedExpression *as_embed(const Expression *expression) {
  return expression ? std::get_if<EmbedExpression>(&expression->node) : nullptr;
}

// Returns the first byte of a nonempty run as an integer constant.
Expression first_byte(const Expression &run) {
  Expression byte = run;
  byte.node = IntegerConstant{static_cast<u8>(std::get<EmbedExpression>(run.node).bytes.front())};
  return byte;
}

// Splits an #embed run that crosses a subscript into two elements, the second starting at the subscript.
void split_run(std::vector<InitializerElement> &elements, u64 subscript) {
  const auto following = std::ranges::lower_bound(elements, subscript, {}, &InitializerElement::index);
  if (following == elements.begin()) return;
  const auto before = std::prev(following);
  const auto *run = as_embed(std::get_if<Expression>(&before->value));
  if (!run || before->index + run->bytes.size() <= subscript) return;
  auto &head = std::get<Expression>(before->value);
  Expression tail = head;
  const auto bytes = run->bytes;
  head.node = EmbedExpression{bytes.substr(0, subscript - before->index)};
  tail.node = EmbedExpression{bytes.substr(subscript - before->index)};
  elements.insert(following, {subscript, tail});
}

// Drops the byte at an index from the #embed run covering it. Other elements stay, since a designation may update them.
void cut_run_at(std::vector<InitializerElement> &elements, u64 index) {
  split_run(elements, index);
  split_run(elements, index + 1);
  const auto at = std::ranges::lower_bound(elements, index, {}, &InitializerElement::index);
  if (at != elements.end() && at->index == index && as_embed(std::get_if<Expression>(&at->value)))
    elements.erase(at);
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
  const auto order = ctx.layout().byte_order;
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

// Returns an error if a byte of the run is not representable in the element type (C23 6.7.1p5).
std::expected<void, ParseError> check_run_bytes(const Expression &run, TypeRef element) {
  const bool all_fit = std::ranges::all_of(std::get<EmbedExpression>(run.node).bytes, [&](char byte) {
    return fits(IntegerValue{static_cast<u8>(byte), run.type.type}, element);
  });
  if (all_fit) return {};
  else return std::unexpected(ParseError{.code = ParseErrorCode::ConstexprNotRepresentable, .site = run.site});
}

// '[' <constant-expression> ']' (C23 6.7.10p1)
// Returns the designator of a nonnegative subscript. Callers must consume the '[' first.
std::expected<Designator, ParseError> parse_array_designator(ParserState &parser, const Token &bracket) {
  const auto expression = parse_conditional_expression(parser);
  if (!expression) return std::unexpected(expression.error());
  // A subscript must be an integer constant expression (C23 6.7.10p7).
  const auto value = evaluate_integer_constant(*expression);
  if (!value) return std::unexpected(to_parse_error(value.error()));
  else if (is_negative(*value))
    return std::unexpected(ParseError{ParseErrorCode::ArrayDesignatorNegative, expression->site});
  // Reject a GNU array range designator ('[' <constant-expression> '...' <constant-expression> ']'), which is
  // unsupported.
  else if (next_is(parser.tokens, Punct::Dot3))
    return std::unexpected(ParseError{ParseErrorCode::UnsupportedInitializer, parser.tokens.peek()});
  else if (const auto closed = read_punct(parser.tokens, Punct::RBrack); !closed)
    return std::unexpected(closed.error());
  else return Designator{bracket, ArraySubscript{value->bits, expression->site}};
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
// Returns the designator for a member name. Callers must consume the '.' first.
std::expected<Designator, ParseError> parse_member_designator(ParserTokens &tokens, CompileContext &ctx,
                                                              const Token &dot) {
  const auto name = read_name(tokens, ctx);
  if (!name) return std::unexpected(name.error());
  else return Designator{dot, *name};
}

// <designation> ::= <designator-list> '=' (C23 6.7.10p1)
// Returns the designators and consumes the '=' after them. Returns an empty list if no designator is next.
std::expected<std::vector<Designator>, ParseError> parse_designation(ParserState &parser) {
  std::vector<Designator> designators;
  while (next_is_designator(parser.tokens)) {
    const Token &opener = parser.tokens.advance();
    const auto designator = opener.is_punct(Punct::Dot) ? parse_member_designator(parser.tokens, parser.ctx, opener)
                                                        : parse_array_designator(parser, opener);
    if (!designator) return std::unexpected(designator.error());
    else designators.push_back(*designator);
  }
  if (!designators.empty() && !match(parser.tokens, Punct::Eq))
    return std::unexpected(missing_syntax(ParseErrorCode::ExpectedEqualOrDesignator, parser.tokens));
  else return designators;
}

bool next_is_embed(ParserTokens &tokens) {
  const auto &token = tokens.peek();
  return token.is_category(CCategory::Embed) && !token.has_flag(CTokenFlag::Diagnosed);
}

// Returns an initializer holding the bytes of the next token as one run. The next token must be an #embed resource.
std::expected<ParsedInitializer, ParseError> parse_embed_run(ParserState &parser) {
  const Token &embed = parser.tokens.advance();
  const QualifiedType type{parser.ctx.builtin_types().get(IntKind::Int), {}};
  return ParsedInitializer{
      .start = embed, .value = Expression{type, ValueCategory::RValue, embed, EmbedExpression{embed.decoded_str}}};
}

// [<designation>] <initializer> (C23 6.7.10p1)
// Returns the initializer with the designators written before it. An #embed resource stands for one initializer per
// byte (C23 6.10.3.1p6, p7).
std::expected<ParsedInitializer, ParseError> parse_designated_initializer(ParserState &parser) {
  auto designators = parse_designation(parser);
  if (!designators) return std::unexpected(designators.error());
  auto initializer = next_is_embed(parser.tokens) ? parse_embed_run(parser) : parse_initializer(parser);
  if (!initializer) return initializer;
  initializer->designators = std::move(*designators);
  return initializer;
}

// <braced-initializer> ::= '{' '}' | '{' <initializer-list> [','] '}' (C23 6.7.10)
// <initializer-list> ::= [<designation>] <initializer> (',' [<designation>] <initializer>)*
// Returns the items of the list, which are none for '{}'. The next token must be the '{'.
std::expected<std::vector<ParsedInitializer>, ParseError> parse_braced_initializer(ParserState &parser) {
  const Token &brace = parser.tokens.advance();
  std::vector<ParsedInitializer> items;
  if (match(parser.tokens, Punct::RBrace)) {
    if (parser.ctx.options().std >= CStd::C23) return items;
    else return std::unexpected(ParseError{ParseErrorCode::EmptyInitializerRequiresC23, brace});
  }
  do {
    auto item = parse_designated_initializer(parser);
    if (!item) return std::unexpected(item.error());
    else items.push_back(std::move(*item));
  } while (match_separator(parser.tokens));
  if (const auto closed = read_punct(parser.tokens, Punct::RBrace); !closed) return std::unexpected(closed.error());
  else return items;
}

// Returns the error for a designator that does not apply to the object. A '[' needs an array (C23 6.7.10p7), and a '.'
// needs a structure or union (C23 6.7.10p8).
ParseError inapplicable_designator(const Designator &designator) {
  const bool is_subscript = std::holds_alternative<ArraySubscript>(designator.target);
  return {is_subscript ? ParseErrorCode::DesignatorForScalar : ParseErrorCode::FieldNameNotInRecord, designator.site};
}

// Returns the error for an item after the last subobject (C23 6.7.10p3). The message quotes the kind of the initialized
// object (i.e., array, struct, union or scalar).
ParseError excess_initializer(const ParsedInitializer &item, std::string_view kind) {
  return {.code = ParseErrorCode::ExcessInitializers, .site = item.start, .quoted_text = kind};
}

// Returns an error for a subscript at or beyond the array's bound (C23 6.7.10p3), or beyond what size_t can count if
// the bound is unknown.
std::expected<void, ParseError> check_subscript(const ArraySubscript &subscript, const ArrayType &array,
                                                CompileContext &ctx) {
  if (array.count && subscript.value >= *array.count)
    return std::unexpected(ParseError{ParseErrorCode::ArrayDesignatorTooLarge, subscript.site});
  else if (subscript.value >= size_max(ctx.layout()))
    return std::unexpected(ParseError{ParseErrorCode::ArrayTooLarge, subscript.site});
  else return {};
}

// Returns the indexes, outermost first, from an object of the given type to the subobject selected by the designators.
// A subscript gives an array's index and a name gives a member's position. A member inside an anonymous structure or
// union adds the index of that anonymous member before its own.
std::expected<std::vector<u64>, ParseError> find_designated_subobject(TypeRef object,
                                                                      std::span<const Designator> designators,
                                                                      CompileContext &ctx) {
  std::vector<u64> indexes;
  for (const auto &designator : designators) {
    const auto *subscript = std::get_if<ArraySubscript>(&designator.target);
    const auto *array = std::get_if<const ArrayType *>(&object);
    const auto *record = std::get_if<const RecordType *>(&object);
    if (subscript && array) {
      if (const auto checked = check_subscript(*subscript, **array, ctx); !checked)
        return std::unexpected(checked.error());
      indexes.push_back(subscript->value);
      object = (*array)->element.type;
    } else if (!subscript && record) {
      const auto &name = std::get<Token>(designator.target);
      const auto type = append_member_indexes(**record, name.ident_id(), indexes);
      if (!type) return std::unexpected(error_at(ParseErrorCode::UnknownMember, name));
      object = type->type;
    } else return std::unexpected(inapplicable_designator(designator));
  }
  return indexes;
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

// Returns a string literal with the type of the initialized array (C23 6.7.10p15, p16). If the size is unknown, the
// literal sets the bound. Rejects any other expression, an incompatible code unit type or an overlong literal, and
// reports the error at the caller's token. Callers must pass an array type.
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

// Returns a string literal retyped to the array's type, or the value converted by simple assignment (C23 6.7.10p12,
// p14). Reports an error at the caller's token if simple assignment forbids the conversion (C23 6.5.16.1p1) or a
// non-constant value has static or thread storage duration (C23 6.7.10p5).
std::expected<Expression, ParseError> convert_expression_initializer(const Expression &value, QualifiedType type,
                                                                     StorageDuration duration, const Token &token,
                                                                     CompileContext &ctx) {
  if (is_array(type.type)) return convert_string_initializer(value, type, token, ctx);
  else if (const auto converted = convert_for_assignment(value, type, ctx); !converted)
    return std::unexpected(ParseError{ParseErrorCode::InvalidAssignment, token});
  else if (duration == StorageDuration::Automatic) return *converted;
  else if (const auto constant = check_constant_initializer(*converted, ctx.layout()); !constant)
    return std::unexpected(to_parse_error(constant.error()));
  else return *converted;
}

// Returns the single expression of a braced initializer for a scalar (C23 6.7.10p12) or a whole character or wide
// character array (C23 6.7.10p15, p16).
std::expected<Expression, ParseError> braced_expression(const ParsedInitializer &braced, std::string_view kind) {
  const auto &items = std::get<std::vector<ParsedInitializer>>(braced.value);
  if (items.empty())
    return std::unexpected(ParseError{.code = ParseErrorCode::ExpectedExpression,
                                      .site = site_after_token(braced.start),
                                      .prefer_token_diagnostic = true});
  const auto &first = items.front();
  // A scalar has no subobject, so reject any designator (C23 6.7.10p7, p8).
  if (!first.designators.empty()) return std::unexpected(inapplicable_designator(first.designators.front()));
  // A scalar takes at most one pair of braces (C23 6.7.10p12).
  else if (std::holds_alternative<std::vector<ParsedInitializer>>(first.value))
    return std::unexpected(ParseError{ParseErrorCode::TooManyBracesAroundScalar, first.start});
  else if (items.size() > 1) return std::unexpected(excess_initializer(items[1], kind));
  // A scalar takes one byte of a run, and a longer run has excess bytes (C23 6.7.10p3).
  const auto &value = std::get<Expression>(first.value);
  const auto *run = as_embed(&value);
  if (run && run->bytes.size() > 1) return std::unexpected(excess_initializer(first, kind));
  else if (run) return first_byte(value);
  else return value;
}

// Returns true if the item is an undesignated string literal initializing a whole character or wide character array
// (C23 6.7.10p15, p16).
bool is_string_initializer(const ParsedInitializer &item, QualifiedType type, CompileContext &ctx) {
  const auto *value = std::get_if<Expression>(&item.value);
  return value && item.designators.empty() && initializes_whole_object(*value, type, ctx);
}

// The items of a braced list not yet converted. An #embed run at the front may be partly converted.
struct RemainingItems {
  std::span<const ParsedInitializer> list;
  // The number of bytes already converted from the front item, an #embed run. Zero if the front item is not a run.
  u64 used = 0;

  bool empty() const noexcept { return list.empty(); }
  const ParsedInitializer &front() const noexcept { return list.front(); }

  // Returns the designators of the front item, or none once part of its run is converted, since a designation selects
  // where a run begins.
  std::span<const Designator> designators() const noexcept {
    if (used == 0) return front().designators;
    else return {};
  }

  // Returns the unconverted bytes of the front item if it is an #embed run, otherwise an empty view.
  std::string_view run() const noexcept {
    const auto *embed = as_embed(std::get_if<Expression>(&front().value));
    return embed ? embed->bytes.substr(used) : std::string_view{};
  }

  void pop() noexcept {
    list = list.subspan(1);
    used = 0;
  }

  // Returns the next bytes of the front run, up to a given count, as one element. Pops the front item once all its
  // bytes are taken.
  Expression take_run(u64 count) {
    Expression taken = std::get<Expression>(front().value);
    taken.node = EmbedExpression{run().substr(0, count)};
    used += count;
    if (run().empty()) pop();
    return taken;
  }
};

std::expected<void, ParseError> convert_subobjects(TypeRef object, std::span<const u64> indexes,
                                                   StorageDuration duration, std::vector<InitializerElement> &elements,
                                                   RemainingItems &items, CompileContext &ctx);

// Returns the initializer converted to the type of its object (C23 6.7.10). The object must be a scalar, an array or a
// complete structure or union.
std::expected<Initializer, ParseError> convert_parsed_initializer(const ParsedInitializer &parsed, QualifiedType type,
                                                                  StorageDuration duration, CompileContext &ctx);

// Returns the byte count stored from the front #embed run as one array element, or nullopt if the object is not an
// integer array or a designator remains. A _Bool array takes each byte as a scalar.
std::optional<u64> place_run(TypeRef object, u64 index, std::span<const u64> inner_indexes,
                             std::vector<InitializerElement> &elements, RemainingItems &items, CompileContext &ctx) {
  const auto *array = std::get_if<const ArrayType *>(&object);
  if (!array || !inner_indexes.empty() || items.run().empty() || !is_integer((*array)->element.type) ||
      is_bool((*array)->element.type))
    return std::nullopt;
  const u64 count = std::min<u64>(items.run().size(), (*array)->count.value_or(size_max(ctx.layout())) - index);
  split_run(elements, index);
  split_run(elements, index + count);
  const auto begin = std::ranges::lower_bound(elements, index, {}, &InitializerElement::index);
  const auto end = std::ranges::lower_bound(elements, index + count, {}, &InitializerElement::index);
  elements.insert(elements.erase(begin, end), {index, items.take_run(count)});
  return count;
}

// Returns the elements of the subaggregate, with the next items overwriting the earlier elements of the enclosing list,
// and removes the items it converts from the front. An earlier string literal supplies one element per code unit.
// Rejects an earlier expression of structure or union type, since such an expression has no elements to overwrite.
std::expected<Initializer, ParseError> convert_subaggregate(TypeRef object, std::span<const u64> indexes,
                                                            StorageDuration duration, const Initializer &previous,
                                                            RemainingItems &items,
                                                            CompileContext &ctx) {
  const auto *expression = std::get_if<Expression>(&previous);
  if (expression && is_record(object))
    return std::unexpected(ParseError{ParseErrorCode::UnsupportedInitializer, items.front().start});
  const auto list = expression ? string_elements(*expression, ctx) : std::get<InitializerList>(previous);
  std::vector<InitializerElement> elements(list.elements.begin(), list.elements.end());
  if (const auto converted = convert_subobjects(object, indexes, duration, elements, items, ctx); !converted)
    return std::unexpected(converted.error());
  else return copy_list(elements, ctx);
}

// Returns the new value of a subobject after converting the next item into it or into a designated part of it. Without
// braces, an automatic structure or union takes an expression of compatible type whole (C23 6.7.10p14), and an array
// takes a string literal whole (C23 6.7.10p15, p16). Otherwise the subobject takes as many following items as it has
// members or elements (C23 6.7.10p21). Removes the items it converts from the front. Callers must pass at least one
// item.
std::expected<Initializer, ParseError> convert_element(QualifiedType type, std::span<const u64> indexes,
                                                       StorageDuration duration, const Initializer &previous,
                                                       RemainingItems &items, CompileContext &ctx) {
  const ParsedInitializer &item = items.front();
  const auto *value = std::get_if<Expression>(&item.value);
  // A scalar takes the first byte of a run, so convert that byte alone (C23 6.10.3.1p6, p7, 6.7.10p21).
  if (indexes.empty() && !items.run().empty() && !is_array(type.type) && !is_record(type.type)) {
    const ParsedInitializer byte{.start = item.start, .value = first_byte(items.take_run(1))};
    return convert_parsed_initializer(byte, type, duration, ctx);
  }
  // A designation or omitted braces initialize part of a subaggregate from the enclosing list, so start from its
  // earlier elements (C23 6.7.10p20, p21).
  if (!indexes.empty() || (value && !initializes_whole_object(*value, type, ctx)))
    return convert_subaggregate(type.type, indexes, duration, previous, items, ctx);
  items.pop();
  return convert_parsed_initializer(item, type, duration, ctx);
}

// Converts items into the subobjects of the array, structure or union in initialization order (C23 6.7.10p18),
// starting at the designated one or at the first. Stops after the last subobject, after the last item, or before an
// item with a designation. Removes the items it converts from the front. Callers must pass at least one item.
std::expected<void, ParseError> convert_subobjects(TypeRef object, std::span<const u64> indexes,
                                                   StorageDuration duration, std::vector<InitializerElement> &elements,
                                                   RemainingItems &items, CompileContext &ctx) {
  std::optional<u64> index = indexes.empty() ? first_subobject(object) : indexes.front();
  auto inner_indexes = indexes.empty() ? indexes : indexes.subspan(1);
  do {
    if (const auto placed = place_run(object, *index, inner_indexes, elements, items, ctx)) {
      // The subobject after the last one filled by the run.
      index = next_subobject(object, *index + *placed - 1, ctx);
      continue;
    }
    const auto type = subobject_type(object, *index);
    // A flexible array member takes no initializer (Clang's ext_flexible_array_init).
    if (is_incomplete_array(type.type))
      return std::unexpected(ParseError{ParseErrorCode::FlexibleArrayInitialization, items.front().start});
    // A union holds one value at a time, so a designated member replaces the earlier one (C23 6.7.2.1p18).
    if (is_union(object))
      std::erase_if(elements, [&](const InitializerElement &element) { return element.index != *index; });
    cut_run_at(elements, *index);
    auto &value = find_or_add_element(elements, *index);
    const auto converted = convert_element(type, inner_indexes, duration, value, items, ctx);
    if (!converted) return std::unexpected(converted.error());
    else value = *converted;
    inner_indexes = {};
    index = next_subobject(object, *index, ctx);
  } while (index && !items.empty() && items.designators().empty());
  return {};
}

// <initializer-list> ::= [<designation>] <initializer> (',' [<designation>] <initializer>)* (C23 6.7.10)
// Returns the initialized subobjects of an array, structure or union, and removes the items it uses from the front. An
// item with a designation selects the subobject where initialization continues. Callers must pass at least one item.
std::expected<Initializer, ParseError> convert_initializer_list(TypeRef object, RemainingItems &items,
                                                                StorageDuration duration, CompileContext &ctx) {
  std::vector<InitializerElement> elements;
  do {
    const auto indexes = find_designated_subobject(object, items.designators(), ctx);
    if (!indexes) return std::unexpected(indexes.error());
    else if (const auto converted = convert_subobjects(object, *indexes, duration, elements, items, ctx); !converted)
      return std::unexpected(converted.error());
  } while (!items.empty() && !items.designators().empty());
  return copy_list(elements, ctx);
}

// <braced-initializer> ::= '{' '}' | '{' <initializer-list> [','] '}' (C23 6.7.10)
// Returns the expression for a braced scalar, or for a braced string literal initializing an array. Otherwise it
// returns a list, including for '{}'. Rejects an item left after the last subobject (C23 6.7.10p3).
std::expected<Initializer, ParseError> convert_braced_initializer(const ParsedInitializer &braced, QualifiedType type,
                                                                  StorageDuration duration, CompileContext &ctx) {
  RemainingItems items{std::get<std::vector<ParsedInitializer>>(braced.value)};
  if (items.empty()) return InitializerList{};
  const auto kind = initializer_kind(type.type);
  // A string literal in braces initializes the whole array (C23 6.7.10p15, p16).
  const bool is_list =
      is_record(type.type) || (is_array(type.type) && !is_string_initializer(items.front(), type, ctx));
  if (!is_list) {
    const auto value = braced_expression(braced, kind);
    if (!value) return std::unexpected(value.error());
    else return convert_expression_initializer(*value, type, duration, items.front().start, ctx);
  }
  const auto initializer = convert_initializer_list(type.type, items, duration, ctx);
  if (!initializer) return initializer;
  else if (!items.empty()) return std::unexpected(excess_initializer(items.front(), kind));
  else return initializer;
}

std::expected<Initializer, ParseError> convert_parsed_initializer(const ParsedInitializer &parsed, QualifiedType type,
                                                                  StorageDuration duration, CompileContext &ctx) {
  if (const auto *value = std::get_if<Expression>(&parsed.value))
    return convert_expression_initializer(*value, type, duration, parsed.start, ctx);
  else return convert_braced_initializer(parsed, type, duration, ctx);
}

// Returns the type completed with the bound set by the initializer (C23 6.7.10p15, p16, p23), or InvalidArrayBound at
// the reported token for an empty list (C23 6.7.10p4). Callers must pass an array of unknown size.
std::expected<QualifiedType, ParseError> complete_array_type(const Initializer &initializer, QualifiedType type,
                                                             const Token &start, CompileContext &ctx) {
  u64 bound = 0;
  if (const auto *string = std::get_if<Expression>(&initializer))
    bound = *std::get<const ArrayType *>(string->type.type)->count;
  else if (const auto elements = std::get<InitializerList>(initializer).elements; !elements.empty()) {
    const auto *run = as_embed(std::get_if<Expression>(&elements.back().value));
    bound = elements.back().index + (run ? run->bytes.size() : 1);
  }
  if (bound == 0) return std::unexpected(ParseError{ParseErrorCode::InvalidArrayBound, start});
  else return derive_array_type(std::get<const ArrayType *>(type.type)->element, bound, start, ctx);
}

// Returns an error for the first scalar subobject with a non-constant initializer, or one not exactly representable in
// its type (C23 6.7.1p5). Each code unit of a string literal must be representable too. Callers must pass the converted
// initializer.
std::expected<void, ParseError> check_constexpr_initializer(const Initializer &initializer, QualifiedType type,
                                                            CompileContext &ctx) {
  if (const auto *list = std::get_if<InitializerList>(&initializer)) {
    for (const auto &element : list->elements)
      if (const auto checked =
              check_constexpr_initializer(element.value, subobject_type(type.type, element.index), ctx);
          !checked)
        return checked;
    return {};
  } else if (const auto &expression = std::get<Expression>(initializer); as_embed(&expression))
    return check_run_bytes(expression, type.type);
  else if (is_array(type.type)) return check_string_units(expression, ctx);
  else if (const auto checked = evaluate_named_constant_initializer(expression, type.type, ctx.layout()); !checked)
    return std::unexpected(to_parse_error(checked.error()));
  else return {};
}

// Returns the named constant (C23 6.6p7) of a 'constexpr' object or compound literal. For an array, structure or
// union, checks each scalar subobject (C23 6.7.1p5) and returns the initializer. For a scalar, returns a constant
// expression of its value, or the empty list for '{}' (C23 6.7.10p11).
std::expected<Initializer, ParseError> make_named_constant(const Initializer &initializer, QualifiedType type,
                                                           CompileContext &ctx) {
  if (is_array(type.type) || is_record(type.type)) {
    if (const auto checked = check_constexpr_initializer(initializer, type, ctx); !checked)
      return std::unexpected(checked.error());
    else return initializer;
  }
  // A scalar's list can only be '{}', which holds zero (C23 6.7.10p11).
  else if (std::holds_alternative<InitializerList>(initializer)) return initializer;
  else if (const auto constant =
               evaluate_named_constant_initializer(std::get<Expression>(initializer), type.type, ctx.layout());
           !constant)
    return std::unexpected(to_parse_error(constant.error()));
  else return *constant;
}

} // namespace

std::expected<Expression, ParseError> scalar_initializer_expression(const ParsedInitializer &parsed) {
  if (const auto *value = std::get_if<Expression>(&parsed.value)) return *value;
  else return braced_expression(parsed, "scalar");
}

std::expected<ParsedInitializer, ParseError> parse_initializer(ParserState &parser) {
  const Token &start = parser.tokens.peek();
  if (next_is(parser.tokens, Punct::LBrace)) {
    auto items = parse_braced_initializer(parser);
    if (!items) return std::unexpected(items.error());
    else return ParsedInitializer{.start = start, .value = std::move(*items)};
  } else if (auto value = parse_assignment_expression(parser); !value) return std::unexpected(value.error());
  else return ParsedInitializer{.start = start, .value = std::move(*value)};
}

std::expected<ParsedInitializer, ParseError> parse_initializer_without_tags(ParserState &parser, SourceSite site) {
  const auto tag_type_count = parser.ctx.types().tag_type_count();
  auto parsed = parse_initializer(parser);
  if (parsed && parser.ctx.types().tag_type_count() != tag_type_count)
    return std::unexpected(ParseError{ParseErrorCode::TagInUnderspecifiedDeclaration, site});
  else return parsed;
}

std::expected<InitializedObject, ParseError> initialize_object(const ParsedInitializer &parsed, QualifiedType type,
                                                               StorageDuration duration,
                                                               const DeclarationProperties &properties,
                                                               CompileContext &ctx) {
  const auto initializer = convert_parsed_initializer(parsed, type, duration, ctx);
  if (!initializer) return std::unexpected(initializer.error());
  else if (is_incomplete_array(type.type)) {
    const auto completed = complete_array_type(*initializer, type, parsed.start, ctx);
    if (!completed) return std::unexpected(completed.error());
    type = *completed;
  }
  InitializedObject object{.type = type, .initializer = *initializer};
  if (!properties.storage.constexpr_site) return object;
  const auto constant = make_named_constant(*initializer, type, ctx);
  if (!constant) return std::unexpected(constant.error());
  object.named_constant = ctx.long_arena().make<Initializer>(*constant);
  return object;
}

} // namespace pepp::tc::c
