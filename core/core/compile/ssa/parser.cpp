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
#include <utility>
#include "core/compile/diagnostic/severity.hpp"
#include "core/compile/lex/token_buffer.hpp"
#include "core/compile/ssa/builder.hpp"
#include "core/compile/ssa/lexer.hpp"
#include "core/compile/ssa/parser_error.hpp"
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

// Returns the constant denoted by a literal in a class. If the class is absent or integral, an integer literal yields
// an i64 and a float literal a double.
Con literal_con(const Token &tok, std::optional<ValueClass> cls) {
  if (cls == ValueClass::F32) return Con{float_value<float>(tok)};
  else if (cls == ValueClass::F64 || tok.is_category(Category::Float)) return Con{float_value<double>(tok)};
  return Con{static_cast<i64>(tok.value)};
}

bool is_keyword(const Token &tok, std::string_view keyword) noexcept {
  return tok.category == TokenCategory::Ident && tok.text == keyword;
}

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
  std::unordered_map<std::string_view, NameEntry<Block *>> blocks{};
  std::vector<LiteralArgument> literals{};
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
  Parser(DiagnosticTable &diag, Module &module, std::string_view text, support::SourceFileID file);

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
  // <caret-id> : <terminator>
  void entry_block(Body &body, std::span<const Parameter> params);
  // <caret-id> <block-arg-list>? : <terminator>
  void block(Body &body);
  // Reads the jump that ends the block, then places the block.
  void terminator(Body &body, Block *block);
  // <caret-id> ('(' <operand-list> ')')?
  void successor(Body &body, Block *from, std::size_t target, BlockCall &call, std::vector<Ref> &args);
  // Reads an operand and returns its Ref. Converts a literal in the given class.
  Ref operand(Body &body, std::optional<ValueClass> cls);
  // Reads the offset attached to the symbol just read (e.g., @a+4, @a-4). Returns 0 if there is none.
  i64 offset();
  // If a value or block is undefined, reports each one and returns false. Otherwise fills in the literal jump
  // arguments, and returns false if one is out of range.
  bool finish(Body &body);

  // Returns the entry for the name, creating it on first sight.
  NameEntry<Ref> &value_entry(Body &body, const Token &name);
  NameEntry<Block *> &block_entry(Body &body, const Token &label);
  // Returns the value's Ref. Rejects a second definition with another class.
  Ref define_value(Body &body, const Token &name, ValueClass cls);
  // Returns the block. Rejects a second definition.
  Block *define_block(Body &body, const Token &label);

  // Reads a data type and returns it with its promoted class. Rejects a type that has none.
  std::pair<DataType, ValueClass> data_type();
  // Reads a value class (e.g., i16).
  ValueClass value_class_name();

  bool at_operand();
  bool at_literal();
  std::optional<Token> match_punct(Punct p);
  std::optional<Token> match_keyword(std::string_view keyword);
  void expect_punct(Punct p);
  Token expect(TokenCategory category, NullaryError error);
  Token expect(Category category, NullaryError error) { return expect(lex::category_of(category), error); }
  // ( <item> (, <item>)* )
  template <typename Item> void parenthesized(Item &&item);
  // { <attribute-entry> (, <attribute-entry>)* }. The callback reads what follows '=' and returns false for an unknown
  // key.
  template <typename Value> void dictionary(Value &&value);
  ParserError missing(NullaryError error);
  // Skip to the next define or target.
  void synchronize();

  DiagnosticTable &_diag;
  Module &_module;
  Lexer _lexer;
  Cursor _cursor;
};

Parser::Parser(DiagnosticTable &diag, Module &module, std::string_view text, support::SourceFileID file)
    : _diag(diag), _module(module), _lexer(support::SeekableData(text), file), _cursor(_lexer) {}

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
  terminator(body, start);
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
  terminator(body, block);
}

void Parser::terminator(Body &body, Block *block) {
  const Token &next = _cursor.peek();
  const auto op = next.category == TokenCategory::Ident ? jump_op(next.text) : std::nullopt;
  if (!op) throw missing(NullaryError::Terminator_Expected);
  _cursor.advance();
  Jump jump{*op};
  std::array<std::vector<Ref>, 2> args;
  if (*op == JumpOp::Brif) {
    jump.arg = operand(body, std::nullopt);
    expect_punct(Punct::Comma);
  } else if (*op == JumpOp::Ret && !_cursor.peek().is_punct(Punct::RBrace) &&
             !_cursor.peek().is_category(Category::CaretId)) {
    // Only the closing brace or a block can follow a ret without an operand.
    jump.arg = operand(body, promoted_class(body.fn.signature.result.type));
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
    } else args.push_back(operand(body, std::nullopt));
  });
  call.args = args;
}

Ref Parser::operand(Body &body, std::optional<ValueClass> cls) {
  if (!at_operand()) throw missing(NullaryError::Operand_Expected);
  const Token tok = _cursor.advance();
  if (tok.is_category(Category::ValueId)) return value_entry(body, tok).target;
  else if (tok.is_category(Category::SymbolRefId)) {
    const auto symbol = _module.names.intern(tok.string_value());
    return body.builder.get_con(Con{SymbolAddress{symbol, offset()}});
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
  // I16 is a placeholder until the definition.
  if (added)
    it->second = {body.builder.new_tmp(ValueClass::I16, _module.names.intern(name.text)), false, name.location};
  return it->second;
}

NameEntry<Block *> &Parser::block_entry(Body &body, const Token &label) {
  const auto [it, added] = body.blocks.try_emplace(label.text);
  if (added) it->second = {body.builder.new_block(_module.names.intern(label.text)), false, label.location};
  return it->second;
}

Ref Parser::define_value(Body &body, const Token &name, ValueClass cls) {
  auto &value = value_entry(body, name);
  if (!value.defined) body.builder.set_tmp_class(value.target, cls);
  else if (body.fn.tmps[value.target.index].cls != cls)
    throw ParserError(UnaryError::Class_Mismatch, name.text, name.location);
  value.defined = true;
  return value.target;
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

template <typename Item> void Parser::parenthesized(Item &&item) {
  expect_punct(Punct::LParen);
  do item();
  while (match_punct(Punct::Comma));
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
  const auto at_item = [](const Token &tok) { return is_keyword(tok, "define") || is_keyword(tok, "target"); };
  while (!_cursor.peek().is_eof() && !at_item(_cursor.peek())) _cursor.advance();
}

} // namespace

std::vector<std::unique_ptr<Function>> parse(DiagnosticTable &diag, Module &module, std::string_view text,
                                             support::SourceFileID file) {
  return Parser(diag, module, text, file).functions();
}

} // namespace pepp::tc::ssa
