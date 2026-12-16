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
#include "core/compile/ssa/parser.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <concepts>
#include <limits>
#include <locale>
#include <optional>
#include <span>
#include <sstream>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include "core/compile/diagnostic/severity.hpp"
#include "core/compile/lex/token_buffer.hpp"
#include "core/compile/ssa/builder.hpp"
#include "core/compile/ssa/lexer.hpp"
#include "core/compile/ssa/parser_error.hpp"
#include "core/math/bitmanip/enums.hpp"
#include "core/math/bitmanip/strings.hpp"

namespace pepp::tc::ssa {

namespace {
using lex::TokenCategory;
using NullaryError = ParserError::NullaryError;
using UnaryError = ParserError::UnaryError;
using Cursor = lex::TokenBuffer<Token, Lexer>;

// Converts a decimal literal in the classic locale. Returns nullopt for a value too large for T. Uses a stream, since
// floating-point std::from_chars needs macOS 26 and strtod follows the locale set by Qt. A stream applies strtof to a
// float ([facet.num.get.virtuals]p3), which rounds once.
template <std::floating_point T> std::optional<T> decimal_value(std::string_view text) {
  std::istringstream in{std::string{text}};
  in.imbue(std::locale::classic());
  T value{};
  in >> value;
  // libc++ also sets failbit on underflow. The value is then a subnormal or zero, which we accept.
  if (in.fail() && !(std::fabs(value) < std::numeric_limits<T>::min())) return std::nullopt;
  return value;
}

// Converts an infinity or NaN literal, inverting the printer's float_text(). Returns nullopt if the payload reaches the
// quiet bit.
template <std::floating_point T> std::optional<T> nonfinite_value(std::string_view text) {
  using Bits = FloatBits<T>;
  const bool negative = text.starts_with('-');
  if (negative) text.remove_prefix(1);
  Bits raw = std::bit_cast<Bits>(std::numeric_limits<T>::infinity());
  if (text.starts_with("NaN")) raw |= quiet_bit<T>;
  if (const auto colon = text.find(':'); colon != text.npos) {
    // Skip ":0x".
    const auto payload = bits::from_chars_exact<u64>(text.substr(colon + 3), 16);
    if (!payload || *payload >= quiet_bit<T>) return std::nullopt;
    raw |= static_cast<Bits>(*payload);
  }
  if (negative) raw |= Bits{1} << (8 * sizeof(T) - 1);
  return std::bit_cast<T>(raw);
}

// Returns the literal as a T. Rejects one out of range.
template <std::floating_point T> T float_value(const Token &tok) {
  const bool is_decimal = tok.text.find_first_of("IN") == std::string_view::npos;
  const auto value = is_decimal ? decimal_value<T>(tok.text) : nonfinite_value<T>(tok.text);
  if (!value) throw ParserError(UnaryError::Literal_OutOfRange, tok.text, tok.location);
  return *value;
}

// Returns the constant denoted by a literal in a class. An integer literal yields an i64 and a float literal a double,
// unless the class is floating-point. Rejects a float literal in an integer class.
Con literal_con(const Token &tok, std::optional<ValueClass> cls) {
  const bool is_float = tok.is_category(Category::Float);
  if (cls == ValueClass::F32) return Con{float_value<float>(tok)};
  else if (cls == ValueClass::F64 || (is_float && !cls)) return Con{float_value<double>(tok)};
  else if (is_float) throw ParserError(UnaryError::Constant_Class, tok.text, tok.location);
  return Con{static_cast<i64>(tok.value)};
}

// Returns the Bits or Float type as wide as the class.
DataType data_type_of(ValueClass cls) noexcept {
  return {is_integer(cls) ? Encoding::Bits : Encoding::Float, static_cast<u8>(8 * size_of(cls))};
}

// Returns the Operation for an op and its suffix, or nullopt if the suffix is wrong or missing. If the text omits the
// data type, takes it from the class of the first operand, as the printer omits it. Uses the alignment, which must be a
// power of two, only for alloc.
std::optional<Operation> make_operation(Op op, std::optional<std::string_view> suffix, ValueClass first,
                                        u32 alignment) {
  using namespace bits;
  const OpInfo &info = op_info(op);
  if (info.format == OperationFormat::Compare) {
    const auto predicate = suffix ? find_predicate(*suffix) : std::nullopt;
    if (!predicate || !compare_flags(*predicate, data_type_of(first))) return std::nullopt;
    return Operation{op, *predicate, data_type_of(first)};
  } else if (info.format == OperationFormat::Alignment) {
    if (suffix) return std::nullopt;
    return Operation::alloc(alignment);
  }
  std::optional<DataType> type = DataType{};
  if (suffix) type = parse_data_type(*suffix);
  else if (any(info.encodings & (Encoding::Bits | Encoding::Float))) type = data_type_of(first);
  if (!type || !accepts_type({op, *type})) return std::nullopt;
  return Operation{op, *type};
}

bool is_keyword(const Token &tok, std::string_view keyword) noexcept {
  return tok.category == TokenCategory::Ident && tok.text == keyword;
}

// Returns true for the keyword that starts a target or a function.
bool starts_item(const Token &tok) noexcept { return is_keyword(tok, "define") || is_keyword(tok, "target"); }

// A value or block name seen in the function being read, as in ForwardRefVals of LLVM's LLParser. A Ref is an index, so
// a use before the definition needs no rewriting.
template <typename T> struct NameEntry {
  T target{};
  bool defined = false;
  support::SourceLocation first_location;
};

// A literal argument of a jump, converted once the class of its parameter is known.
struct LiteralArgument {
  Block *from;
  // Indexes into Jump::targets and BlockCall::args.
  std::size_t target, index;
  Token literal;
};

// The state of the function being read.
struct Body {
  Function &fn;
  Builder builder;
  std::unordered_map<std::string_view, NameEntry<Ref>> values{};
  // Indices of the temporaries assigned a class by a definition or a trailing type.
  std::unordered_set<u32> typed{};
  std::unordered_map<std::string_view, NameEntry<Block *>> blocks{};
  std::vector<LiteralArgument> literals{};
};

// An operand as written. In an instruction, a literal's class is in the trailing type, after all operands.
struct Operand {
  Token token;
  // Bytes added to a symbol's address.
  i64 offset = 0;
};

// The attribute dictionary of an instruction.
struct Attributes {
  // In bytes.
  std::optional<u32> alignment;
  support::SourceLocation location;
};

// A parameter of the function and of its start block.
struct Parameter {
  Token name;
  ValueClass cls;
};

// Recursive descent parser for the text form of the IL.
// See: grammar.md
class Parser {
public:
  Parser(DiagnosticTable &diag, Module &module, support::SourceFileTable &sources, const c::DataLayout &layout,
         std::string_view text, support::SourceFileID file);

  // (<target> | <function>)*
  std::vector<std::unique_ptr<Function>> functions();

private:
  // define <linkage>? <symbol-ref-id> <signature> { <entry-block> <block>* }
  // Returns nullptr if a value or block is undefined.
  std::unique_ptr<Function> function();
  // (internal | common)?
  Linkage linkage();
  // ( <param-list>? ) (-> <data-type>)? (attributes <dictionary-attribute>)?
  std::vector<Parameter> signature(Function &fn);
  // Reads the dictionary of section attributes into the function.
  void section_attributes(Function &fn);
  // <caret-id> : <instruction>* <terminator>
  void entry_block(Body &body, std::span<const Parameter> params);
  // <caret-id> <block-arg-list>? : <instruction>* <terminator>
  void block(Body &body);
  // <instruction>* <terminator>
  void block_body(Body &body, Block *block);
  // (<value-id> =)? <operation> <operand-list> <dictionary-attribute>? : <trailing-type>
  // (<value-id> =)? call <operand> '(' <operand-list>? ')' <dictionary-attribute>? : <function-type>
  void instruction(Body &body);
  // The rest of the call form, after call.
  void call_instruction(Body &body, const std::optional<Token> &result, const Token &name);
  // The rest of the other form, after the operation.
  void operation_instruction(Body &body, const std::optional<Token> &result, const Token &name, Op op);
  // Defines the result, if there is one, then places the instruction with the source location.
  void place(Body &body, const std::optional<Token> &result, Operation operation, ValueClass cls,
             std::array<Ref, 2> args, const support::SourceLocation &location);
  // Reads the attribute dictionary, if present. Only alloc accepts align.
  Attributes instruction_attributes(Op op);
  u32 alignment();
  // '[' <string-literal> , <integer-literal> , <integer-literal> ']'
  support::SourceLocation source_location();
  // Reads a one-based line or column.
  u32 line_or_column();
  // <value-class> | '(' ')'. Returns nullopt for '(' ')'.
  std::optional<ValueClass> result_class();
  // <function-type>. Returns the parameters and the result, which has zero bits for '(' ')'.
  std::pair<std::vector<AbiParam>, AbiParam> function_type();
  // Reads the jump that ends the block, then places the block.
  void terminator(Body &body, Block *block);
  // <caret-id> ('(' <operand-list> ')')?
  void successor(Body &body, Block *from, std::size_t target, BlockCall &call, std::vector<Ref> &args);
  // <value-id> | <symbol-ref-id> (('+' | '-') <decimal-literal>)? | <integer-literal> | <float-literal> | 'undef'
  Operand read_operand();
  // Returns the operand's Ref, without giving a value a class. Converts a literal in the class, if there is one.
  Ref operand_ref(Body &body, const Operand &operand, std::optional<ValueClass> cls);
  // Reads the offset attached to the symbol just read (e.g., @a+4, @a-4). Returns 0 if there is none.
  i64 offset();
  // If a value or block is undefined, reports each one and returns false. Otherwise fills in the literal jump
  // arguments, and returns false if one cannot be converted.
  bool finish(Body &body);

  // Returns the entry for the name, creating it on first sight.
  NameEntry<Ref> &value_entry(Body &body, const Token &name);
  NameEntry<Block *> &block_entry(Body &body, const Token &label);
  // Gives the value a class and returns its Ref. Rejects a class that differs from an earlier one.
  Ref typed_value(Body &body, const Token &name, ValueClass cls);
  // Like typed_value(), but also marks the value as defined.
  Ref define_value(Body &body, const Token &name, ValueClass cls);
  // Returns the block. Rejects a second definition.
  Block *define_block(Body &body, const Token &label);

  // Reads a data type and returns it with its promoted class. Rejects a type that has none.
  std::pair<DataType, ValueClass> data_type();
  // Reads a value class (e.g., i16).
  ValueClass value_class_name();

  bool at_instruction();
  bool at_operand();
  bool at_literal();
  std::optional<Token> match_punct(Punct p);
  std::optional<Token> match_keyword(std::string_view keyword);
  void expect_punct(Punct p);
  Token expect(TokenCategory category, NullaryError error);
  Token expect(Category category, NullaryError error) { return expect(lex::category_of(category), error); }
  // <item> (, <item>)*
  template <typename Item> void comma_list(Item &&item);
  // '(' <item> (, <item>)* ')'
  template <typename Item> void parenthesized(Item &&item);
  // '(' (<item> (, <item>)*)? ')'
  template <typename Item> void parenthesized_or_empty(Item &&item);
  // { <attribute-entry> (, <attribute-entry>)* }. The callback reads what follows '=' and returns false for an unknown
  // key.
  template <typename Value> void dictionary(Value &&value);
  ParserError missing(NullaryError error);
  // Skip to the next define or target.
  void synchronize();

  DiagnosticTable &_diag;
  Module &_module;
  support::SourceFileTable &_sources;
  const c::DataLayout &_layout;
  Lexer _lexer;
  Cursor _cursor;
};

Parser::Parser(DiagnosticTable &diag, Module &module, support::SourceFileTable &sources, const c::DataLayout &layout,
               std::string_view text, support::SourceFileID file)
    : _diag(diag), _module(module), _sources(sources), _layout(layout), _lexer(support::SeekableData(text), file),
      _cursor(_lexer) {}

std::vector<std::unique_ptr<Function>> Parser::functions() {
  std::vector<std::unique_ptr<Function>> ret;
  while (!_cursor.peek().is_eof()) {
    try {
      if (match_keyword("define")) {
        if (auto fn = function()) ret.push_back(std::move(fn));
      } else if (match_keyword("target")) {
        // Discard the target, since the Module has no data layout yet.
        expect(TokenCategory::Ident, NullaryError::Name_Expected);
      } else throw ParserError(UnaryError::Token_Invalid, token_repr(_cursor.peek()), _cursor.peek().location);
    } catch (const ParserError &e) {
      _diag.add_message(e.loc, e.what(), Severity::Fatal);
      synchronize();
    }
    _cursor.release();
  }
  return ret;
}

std::unique_ptr<Function> Parser::function() {
  auto ret = std::make_unique<Function>();
  ret->linkage = linkage();
  ret->name = _module.names.intern(expect(Category::SymbolRefId, NullaryError::Symbol_Expected).string_value());
  const auto params = signature(*ret);
  Body body{*ret, Builder(*ret)};
  expect_punct(Punct::LBrace);
  entry_block(body, params);
  while (!match_punct(Punct::RBrace)) block(body);
  if (!finish(body)) return nullptr;
  return ret;
}

Linkage Parser::linkage() {
  if (match_keyword("internal")) return Linkage::Internal;
  else if (match_keyword("common")) return Linkage::Common;
  return Linkage::External;
}

std::vector<Parameter> Parser::signature(Function &fn) {
  std::vector<Parameter> ret;
  std::vector<AbiParam> params;
  bool variadic = false;
  expect_punct(Punct::LParen);
  if (!match_punct(Punct::RParen)) {
    do {
      variadic = match_punct(Punct::Dot3).has_value();
      if (!variadic) {
        const Token name = expect(Category::ValueId, NullaryError::Value_Expected);
        expect_punct(Punct::Colon);
        const auto [type, cls] = data_type();
        ret.push_back({name, cls});
        params.push_back({type});
      }
    } while (!variadic && match_punct(Punct::Comma));
    expect_punct(Punct::RParen);
  }
  AbiParam result;
  if (match_punct(Punct::Arrow)) result = {data_type().first};
  fn.signature = {fn.arena.copy_array<AbiParam>(params), result, variadic};
  if (match_keyword("attributes")) section_attributes(fn);
  return ret;
}

void Parser::section_attributes(Function &fn) {
  dictionary([&](std::string_view key) {
    if (key != "section" && key != "section_flags") return false;
    const Token value = expect(TokenCategory::String, NullaryError::String_Expected);
    auto &field = key == "section" ? fn.section.name : fn.section.flags;
    field = _module.names.intern(value.string_value());
    return true;
  });
}

void Parser::entry_block(Body &body, std::span<const Parameter> params) {
  const Token label = expect(Category::CaretId, NullaryError::Block_Expected);
  expect_punct(Punct::Colon);
  Block *start = define_block(body, label);
  for (const auto &[name, cls] : params) body.builder.append_block_param(start, define_value(body, name, cls));
  block_body(body, start);
}

void Parser::block(Body &body) {
  const Token label = expect(Category::CaretId, NullaryError::Block_Expected);
  Block *block = define_block(body, label);
  if (_cursor.peek().is_punct(Punct::LParen)) {
    parenthesized([&] {
      const Token name = expect(Category::ValueId, NullaryError::Value_Expected);
      expect_punct(Punct::Colon);
      const ValueClass cls = value_class_name();
      body.builder.append_block_param(block, define_value(body, name, cls));
    });
  }
  expect_punct(Punct::Colon);
  block_body(body, block);
}

void Parser::block_body(Body &body, Block *block) {
  while (at_instruction()) instruction(body);
  terminator(body, block);
}

void Parser::instruction(Body &body) {
  std::optional<Token> result;
  if (_cursor.peek().is_category(Category::ValueId)) {
    result = _cursor.advance();
    expect_punct(Punct::Eq);
  }
  // Leave a bad token unread, so that synchronize() can stop at it if it is define.
  const Token &next = _cursor.peek();
  if (next.category != TokenCategory::Ident) throw missing(NullaryError::Operation_Expected);
  const auto op = find_op(next.text.substr(0, next.text.find('.')));
  if (!op) throw ParserError(UnaryError::Operation_Unknown, next.text, next.location);
  const Token name = _cursor.advance();
  if (*op != Op::Call) operation_instruction(body, result, name, *op);
  else if (name.text == op_info(*op).name) call_instruction(body, result, name);
  else throw ParserError(UnaryError::Suffix_Invalid, name.text, name.location);
}

void Parser::call_instruction(Body &body, const std::optional<Token> &result, const Token &name) {
  const Operand callee = read_operand();
  std::vector<Operand> args;
  parenthesized_or_empty([&] { args.push_back(read_operand()); });
  const Attributes attributes = instruction_attributes(Op::Call);
  expect_punct(Punct::Colon);
  auto [params, returned] = function_type();
  if (result && !returned.type.bits) throw ParserError(NullaryError::Result_Mismatch, name.location);
  else if (args.size() != params.size()) throw ParserError(NullaryError::Type_Count, name.location);

  const Ref target = operand_ref(body, callee, std::nullopt);
  std::vector<Ref> refs;
  for (std::size_t i = 0; i < args.size(); ++i)
    refs.push_back(operand_ref(body, args[i], promoted_class(params[i].type)));
  const Ref site = body.builder.new_call_site({refs, {params, returned, false}});
  // A call may discard a result listed in its function type.
  const ValueClass cls = result ? *promoted_class(returned.type) : ValueClass::I16;
  place(body, result, Op::Call, cls, {target, site}, attributes.location);
}

void Parser::operation_instruction(Body &body, const std::optional<Token> &result, const Token &name, Op op) {
  std::vector<Operand> operands;
  comma_list([&] { operands.push_back(read_operand()); });
  const Attributes attributes = instruction_attributes(op);
  expect_punct(Punct::Colon);
  std::vector<ValueClass> classes;
  parenthesized([&] { classes.push_back(value_class_name()); });
  expect_punct(Punct::Arrow);
  const auto where = _cursor.peek().location;
  const auto returned = result_class();
  if (returned.has_value() != result.has_value()) throw ParserError(NullaryError::Result_Mismatch, where);
  const ValueClass cls = returned.value_or(ValueClass::I16);

  const OpInfo &info = op_info(op);
  const auto constraints = info.operand_constraints();
  // Every operation has a first operand.
  const std::size_t arity = info.second_operand == OperandConstraint::None ? 1 : 2;
  if (operands.size() != arity) throw ParserError(UnaryError::Operand_Count, name.text, name.location);
  else if (classes.size() != arity) throw ParserError(NullaryError::Type_Count, name.location);
  else if (info.format == OperationFormat::Alignment && !attributes.alignment)
    throw ParserError(NullaryError::Alignment_Expected, name.location);
  std::optional<std::string_view> suffix;
  // Skip the period.
  if (name.text.size() > info.name.size()) suffix = name.text.substr(info.name.size() + 1);
  const auto operation = make_operation(op, suffix, classes.front(), attributes.alignment.value_or(1));
  if (!operation) throw ParserError(UnaryError::Suffix_Invalid, name.text, name.location);

  std::array<Ref, 2> args;
  for (std::size_t i = 0; i < arity; ++i) {
    const Token &tok = operands[i].token;
    if (tok.is_category(Category::ValueId)) args[i] = typed_value(body, tok, classes[i]);
    else if (classes[i] != operand_class(constraints[i], cls, _layout, operation->unchecked_type()))
      throw ParserError(UnaryError::Constant_Class, tok.text, tok.location);
    else args[i] = operand_ref(body, operands[i], classes[i]);
  }
  place(body, result, *operation, cls, args, attributes.location);
}

void Parser::place(Body &body, const std::optional<Token> &result, Operation operation, ValueClass cls,
                   std::array<Ref, 2> args, const support::SourceLocation &location) {
  const Ref to = result ? define_value(body, *result, cls) : Ref{};
  body.builder.set_current_location(location);
  body.builder.place({operation, cls, to, args});
}

Attributes Parser::instruction_attributes(Op op) {
  Attributes ret;
  if (!_cursor.peek().is_punct(Punct::LBrace)) return ret;
  dictionary([&](std::string_view key) {
    if (key == "align" && op_info(op).format == OperationFormat::Alignment) ret.alignment = alignment();
    else if (key == "loc") ret.location = source_location();
    else return false;
    return true;
  });
  return ret;
}

u32 Parser::alignment() {
  const Token &next = _cursor.peek();
  if (next.category != TokenCategory::Int || !std::has_single_bit(next.value) ||
      next.value > std::numeric_limits<u32>::max())
    throw missing(NullaryError::Alignment_Expected);
  return static_cast<u32>(_cursor.advance().value);
}

support::SourceLocation Parser::source_location() {
  expect_punct(Punct::LBrack);
  const Token file = expect(TokenCategory::String, NullaryError::String_Expected);
  expect_punct(Punct::Comma);
  const u32 line = line_or_column();
  expect_punct(Punct::Comma);
  const u32 column = line_or_column();
  expect_punct(Punct::RBrack);
  // Location is zero-based.
  return {_sources.find_or_add(file.string_value()), support::Location{line - 1, column - 1}};
}

u32 Parser::line_or_column() {
  const Token &next = _cursor.peek();
  // An Int stores a negative value in two's complement, which exceeds Location::MAX.
  if (next.category != TokenCategory::Int || next.value == 0 || next.value > support::Location::MAX)
    throw missing(NullaryError::LineColumn_Expected);
  return static_cast<u32>(_cursor.advance().value);
}

std::optional<ValueClass> Parser::result_class() {
  if (!match_punct(Punct::LParen)) return value_class_name();
  expect_punct(Punct::RParen);
  return std::nullopt;
}

std::pair<std::vector<AbiParam>, AbiParam> Parser::function_type() {
  std::vector<AbiParam> params;
  parenthesized_or_empty([&] { params.push_back({data_type().first}); });
  expect_punct(Punct::Arrow);
  AbiParam result;
  if (!match_punct(Punct::LParen)) result = {data_type().first};
  else expect_punct(Punct::RParen);
  return {std::move(params), result};
}

void Parser::terminator(Body &body, Block *block) {
  const Token &next = _cursor.peek();
  const auto op = next.category == TokenCategory::Ident ? find_jump_op(next.text) : std::nullopt;
  if (!op) throw missing(NullaryError::Terminator_Expected);
  _cursor.advance();
  Jump jump{*op};
  std::array<std::vector<Ref>, 2> args;
  if (*op == JumpOp::Brif) {
    jump.arg = operand_ref(body, read_operand(), std::nullopt);
    expect_punct(Punct::Comma);
  } else if (*op == JumpOp::Ret && !_cursor.peek().is_punct(Punct::RBrace) &&
             !_cursor.peek().is_category(Category::CaretId)) {
    // Only the closing brace or a block can follow a ret without an operand.
    jump.arg = operand_ref(body, read_operand(), promoted_class(body.fn.signature.result.type));
  }
  for (std::size_t i = 0; i < jump_info(*op).target_count; ++i) {
    if (i > 0) expect_punct(Punct::Comma);
    successor(body, block, i, jump.targets[i], args[i]);
  }
  body.builder.place_jump(block, jump);
}

void Parser::successor(Body &body, Block *from, std::size_t target, BlockCall &call, std::vector<Ref> &args) {
  const Token label = expect(Category::CaretId, NullaryError::Block_Expected);
  call.block = block_entry(body, label).target;
  if (!_cursor.peek().is_punct(Punct::LParen)) return;
  parenthesized([&] {
    if (at_literal()) {
      body.literals.push_back({from, target, args.size(), _cursor.advance()});
      args.push_back(Ref{});
    } else args.push_back(operand_ref(body, read_operand(), std::nullopt));
  });
  call.args = args;
}

Operand Parser::read_operand() {
  if (!at_operand()) throw missing(NullaryError::Operand_Expected);
  Operand ret{_cursor.advance()};
  if (ret.token.is_category(Category::SymbolRefId)) ret.offset = offset();
  return ret;
}

Ref Parser::operand_ref(Body &body, const Operand &operand, std::optional<ValueClass> cls) {
  const Token &tok = operand.token;
  if (tok.is_category(Category::ValueId)) return value_entry(body, tok).target;
  else if (tok.is_category(Category::SymbolRefId)) {
    const auto symbol = _module.names.intern(tok.string_value());
    return body.builder.get_con(Con{SymbolAddress{symbol, operand.offset}});
  } else if (tok.category == TokenCategory::Ident) return undef;
  return body.builder.get_con(literal_con(tok, cls));
}

i64 Parser::offset() {
  const Token &next = _cursor.peek();
  if (next.has_space()) return 0;
  else if (next.category == TokenCategory::Int && next.text.starts_with('-'))
    return static_cast<i64>(_cursor.advance().value);
  else if (!next.is_punct(Punct::Plus)) return 0;
  _cursor.advance();
  const Token &digits = _cursor.peek();
  // An integer above the i64 range turns negative in this cast.
  if (digits.has_space() || digits.category != TokenCategory::Int || digits.text.starts_with('-') ||
      static_cast<i64>(digits.value) < 0)
    throw missing(NullaryError::Offset_Expected);
  return static_cast<i64>(_cursor.advance().value);
}

bool Parser::finish(Body &body) {
  bool complete = true;
  const auto report = [&](UnaryError error, std::string_view name, const support::SourceLocation &where) {
    _diag.add_message(where, ParserError::to_string(error, name), Severity::Fatal);
    complete = false;
  };
  for (const auto &[name, value] : body.values)
    if (!value.defined) report(UnaryError::Value_Undefined, name, value.first_location);
  for (const auto &[name, block] : body.blocks)
    if (!block.defined) report(UnaryError::Block_Undefined, name, block.first_location);
  if (!complete) return false;
  for (const auto &[from, target, index, literal] : body.literals) {
    const BlockCall &call = from->jump.targets[target];
    const auto params = call.block->params;
    std::optional<ValueClass> cls;
    if (index < params.size()) cls = body.fn.tmps[params[index].value].cls;
    // Catch here, because skipping to the next define would pass over text after this function.
    try {
      call.args[index] = body.builder.get_con(literal_con(literal, cls));
    } catch (const ParserError &e) {
      _diag.add_message(e.loc, e.what(), Severity::Fatal);
      complete = false;
    }
  }
  return complete;
}

NameEntry<Ref> &Parser::value_entry(Body &body, const Token &name) {
  const auto [it, added] = body.values.try_emplace(name.text);
  // I16 is a placeholder until typed_value() sets the class.
  if (added)
    it->second = {body.builder.new_tmp(ValueClass::I16, _module.names.intern(name.text)), false, name.location};
  return it->second;
}

NameEntry<Block *> &Parser::block_entry(Body &body, const Token &label) {
  const auto [it, added] = body.blocks.try_emplace(label.text);
  if (added) it->second = {body.builder.new_block(_module.names.intern(label.text)), false, label.location};
  return it->second;
}

Ref Parser::typed_value(Body &body, const Token &name, ValueClass cls) {
  const Ref ret = value_entry(body, name).target;
  if (body.typed.insert(ret.index).second) body.builder.set_tmp_class(ret, cls);
  else if (body.fn.tmps[ret.index].cls != cls) throw ParserError(UnaryError::Class_Mismatch, name.text, name.location);
  return ret;
}

Ref Parser::define_value(Body &body, const Token &name, ValueClass cls) {
  const Ref ret = typed_value(body, name, cls);
  value_entry(body, name).defined = true;
  return ret;
}

Block *Parser::define_block(Body &body, const Token &label) {
  auto &block = block_entry(body, label);
  if (block.defined) throw ParserError(UnaryError::Block_Redefined, label.text, label.location);
  block.defined = true;
  return block.target;
}

std::pair<DataType, ValueClass> Parser::data_type() {
  const Token &next = _cursor.peek();
  const auto type = parse_data_type(next.text);
  const auto cls = type ? promoted_class(*type) : std::nullopt;
  if (next.category != TokenCategory::Ident || !cls) throw missing(NullaryError::Type_Expected);
  _cursor.advance();
  return {*type, *cls};
}

ValueClass Parser::value_class_name() {
  const Token &next = _cursor.peek();
  const auto type = parse_data_type(next.text);
  const auto cls = type ? value_class(*type) : std::nullopt;
  // s16 and u16 also have a class, but only an i or f type spells one.
  if (next.category != TokenCategory::Ident || !cls || to_string(*cls) != next.text)
    throw missing(NullaryError::Class_Expected);
  _cursor.advance();
  return *cls;
}

bool Parser::at_instruction() {
  const Token &next = _cursor.peek();
  if (next.category == TokenCategory::Ident) return !find_jump_op(next.text) && !starts_item(next);
  return next.is_category(Category::ValueId);
}

bool Parser::at_operand() {
  const Token &next = _cursor.peek();
  return at_literal() || next.is_category(Category::ValueId) || next.is_category(Category::SymbolRefId) ||
         is_keyword(next, "undef");
}

bool Parser::at_literal() {
  const Token &next = _cursor.peek();
  return next.category == TokenCategory::Int || next.is_category(Category::Float);
}

std::optional<Token> Parser::match_punct(Punct p) {
  if (_cursor.peek().is_punct(p)) return _cursor.advance();
  return std::nullopt;
}

std::optional<Token> Parser::match_keyword(std::string_view keyword) {
  const Token &next = _cursor.peek();
  if (is_keyword(next, keyword)) return _cursor.advance();
  return std::nullopt;
}

void Parser::expect_punct(Punct p) {
  if (!match_punct(p)) throw ParserError(UnaryError::Token_Expected, to_string(p), _cursor.peek().location);
}

Token Parser::expect(TokenCategory category, NullaryError error) {
  if (_cursor.peek().category != category) throw missing(error);
  return _cursor.advance();
}

template <typename Item> void Parser::comma_list(Item &&item) {
  do item();
  while (match_punct(Punct::Comma));
}

template <typename Item> void Parser::parenthesized(Item &&item) {
  expect_punct(Punct::LParen);
  comma_list(item);
  expect_punct(Punct::RParen);
}

template <typename Item> void Parser::parenthesized_or_empty(Item &&item) {
  expect_punct(Punct::LParen);
  if (match_punct(Punct::RParen)) return;
  comma_list(item);
  expect_punct(Punct::RParen);
}

template <typename Value> void Parser::dictionary(Value &&value) {
  expect_punct(Punct::LBrace);
  std::vector<std::string_view> keys;
  do {
    const Token key = expect(TokenCategory::Ident, NullaryError::Name_Expected);
    if (std::ranges::contains(keys, key.text))
      throw ParserError(UnaryError::Attribute_Repeated, key.text, key.location);
    keys.push_back(key.text);
    expect_punct(Punct::Eq);
    if (!value(key.text)) throw ParserError(UnaryError::Attribute_Unknown, key.text, key.location);
  } while (match_punct(Punct::Comma));
  expect_punct(Punct::RBrace);
}

ParserError Parser::missing(NullaryError error) { return ParserError(error, _cursor.peek().location); }

void Parser::synchronize() {
  while (!_cursor.peek().is_eof() && !starts_item(_cursor.peek())) _cursor.advance();
}

} // namespace

std::vector<std::unique_ptr<Function>> parse(DiagnosticTable &diag, Module &module, support::SourceFileTable &sources,
                                             const c::DataLayout &layout, std::string_view text,
                                             support::SourceFileID file) {
  return Parser(diag, module, sources, layout, text, file).functions();
}

} // namespace pepp::tc::ssa
