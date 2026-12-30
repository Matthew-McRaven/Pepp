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
#include <array>
#include <bit>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>
#include "core/compile/diagnostic/severity.hpp"
#include "core/compile/ir_tac/builder.hpp"
#include "core/compile/ir_tac/verifier.hpp"
#include "core/compile/target/register_info.hpp"
#include "core/langs/tac/parser_detail.hpp"
#include "core/math/bitmanip/enums.hpp"
#include "core/math/bitmanip/strings.hpp"

namespace pepp::tc::tac::detail {

// A value or block name of one function. A Ref is an index, so a use before the definition needs no rewriting.
template <typename T> struct NameEntry {
  T target{};
  bool defined = false;
  // Set once a definition or trailing type gives the value its class. Unused for blocks.
  bool typed = false;
  support::SourceLocation first_location;
};

// A literal argument of a successor, converted once the class of its parameter is known.
struct LiteralArgument {
  Block *from;
  // Indexes into Terminator::successors and BlockCall::args.
  std::size_t successor_index, arg_index;
  Token literal;
};

// A partly read function. Its names and literals may depend on later text.
struct Body {
  Function &fn;
  Builder builder;
  std::unordered_map<bts::StringID, NameEntry<Ref>, bts::handle_hash<bts::StringID>> values{};
  std::unordered_map<bts::StringID, NameEntry<Block *>, bts::handle_hash<bts::StringID>> blocks{};
  std::vector<LiteralArgument> literals{};
  // Indexed by Block::id. Each entry locates the block's label, instructions and terminator, in that order.
  std::vector<std::vector<support::SourceLocation>> locations{};
};

// The attribute dictionary of an instruction.
struct Attributes {
  // In bytes.
  std::optional<u32> alignment;
  // In bytes.
  std::optional<u32> size;
  MemFlags memory_flags{};
  support::SourceLocation location;
};

// A parameter of the function and of its entry block.
struct Parameter {
  Token name;
  ValueClass cls;
};

namespace {
// Returns nullopt for a wrong or missing suffix. Without a data type in the suffix, uses the first operand's class.
std::optional<Operation> make_operation(Opcode opcode, std::optional<std::string_view> suffix, ValueClass first,
                                        const Attributes &attributes) {
  const OpcodeInfo &info = opcode_info(opcode);
  if (info.format == OperationFormat::Compare) {
    const auto predicate = suffix ? find_predicate(*suffix) : std::nullopt;
    const DataType type = unsuffixed_type(opcode, first);
    if (!predicate || !applies_to(*predicate, type)) return std::nullopt;
    return Operation{opcode, *predicate, type};
  } else if (info.format == OperationFormat::Alignment) {
    if (suffix) return std::nullopt;
    return Operation::alloc(attributes.alignment.value_or(1));
  } else if (info.format == OperationFormat::Size) {
    if (suffix) return std::nullopt;
    return Operation::blit(attributes.size.value_or(0), attributes.alignment.value_or(1));
  }
  const std::optional<DataType> type = suffix ? find_data_type(*suffix) : unsuffixed_type(opcode, first);
  if (!type || !accepts_type({opcode, *type})) return std::nullopt;
  else if (info.format == OperationFormat::Memory) return Operation::memory(opcode, *type, attributes.memory_flags);
  return Operation{opcode, *type};
}
// Ignores the suffix (e.g., returns cmp for cmp.slt).
std::optional<Opcode> find_opcode_name(std::string_view text) { return find_opcode(text.substr(0, text.find('.'))); }

bool is_literal(const Token &tok) {
  return tok.category == TokenCategory::IntegerConstant || tok.is_category(Category::Float);
}
} // namespace

std::unique_ptr<Function> Parser::parse_function() {
  auto ret = std::make_unique<Function>();
  ret->linkage = parse_linkage();
  ret->name = parse_new_symbol();
  const auto params = parse_signature(*ret);
  Body body{*ret, Builder(*ret)};
  expect_punct(Punct::LBrace);
  parse_entry_block(body, params);
  while (!match_punct(Punct::RBrace)) parse_block(body);
  if (!finish(body)) return nullptr;
  auto errors = verify(*ret, _module);
  if (errors.empty()) errors = verify_form(*ret, _module);
  for (const VerifierError &error : errors) {
    // The parser already rejected any other subject (e.g., an invalid section), so each has a block.
    const auto *point = std::get_if<ProgramPoint>(&error.subject);
    const Block *block = block_of(error.subject);
    if (!block) throw std::logic_error("Parser::parse_function: the error's subject has no block");
    const auto &locations = body.locations[block->id];
    _diag.add_message(locations[point ? point->index + 1 : 0], to_string(error.code, error.argument), Severity::Error);
  }
  if (!errors.empty()) return nullptr;
  return ret;
}

Linkage Parser::parse_linkage() {
  if (match_keyword(Keyword::Internal)) return Linkage::Internal;
  else if (match_keyword(Keyword::Common)) return Linkage::Common;
  else if (match_keyword(Keyword::AvailableExternally)) return Linkage::AvailableExternally;
  return Linkage::External;
}

std::vector<Parameter> Parser::parse_signature(Function &fn) {
  std::vector<Parameter> ret;
  std::vector<AbiParam> params;
  const bool variadic = parse_param_list([&] {
    if (is_machine_form(_module.form)) return params.push_back(parse_abi_param());
    const Token name = expect(Category::ValueId, NullaryError::Value_Expected);
    expect_punct(Punct::Colon);
    params.push_back(parse_abi_param());
    ret.push_back({name, *promoted_class(params.back().type, _module.subtarget.layout)});
  });
  const AbiParam result = parse_signature_result();
  fn.signature = {fn.arena.copy_array<AbiParam>(params), result, variadic};
  if (match_keyword(Keyword::Attributes)) {
    const auto location = _cursor.peek().location;
    parse_dictionary_attribute([&](AttributeKey key) {
      if (key == AttributeKey::NoInline) fn.is_noinline = true;
      else if (key == AttributeKey::Stack) parse_stack_slots(fn);
      else return parse_section_attribute(key, fn.section);
      return true;
    });
    check_section(fn.section, location);
  }
  return ret;
}

void Parser::parse_stack_slots(Function &fn) {
  expect_punct(Punct::LBrack);
  parse_comma_list([&] { fn.new_stack_slot(parse_stack_slot()); });
  expect_punct(Punct::RBrack);
}

template <std::integral T> T Parser::parse_slot_bytes() {
  const Token &next = _cursor.peek();
  if (next.category != TokenCategory::IntegerConstant || !std::in_range<T>(static_cast<i64>(next.value)))
    throw missing(NullaryError::SlotBytes_Expected);
  return static_cast<T>(_cursor.advance().value);
}

StackSlot Parser::parse_stack_slot() {
  expect_punct(Punct::LBrack);
  StackSlot ret{.size = parse_slot_bytes<u32>()};
  expect_punct(Punct::Comma);
  ret.alignment = parse_alignment();
  if (match_punct(Punct::Comma)) ret.entry_offset = parse_slot_bytes<i32>();
  expect_punct(Punct::RBrack);
  return ret;
}

void Parser::parse_entry_block(Body &body, std::span<const Parameter> params) {
  const Token label = expect(Category::CaretId, NullaryError::Block_Expected);
  expect_punct(Punct::Colon);
  Block *entry = define_block(body, label);
  for (const auto &[name, cls] : params) body.builder.append_block_param(entry, define_value(body, name, cls));
  parse_block_body(body, entry, label.location);
}

void Parser::parse_block(Body &body) {
  const Token label = expect(Category::CaretId, NullaryError::Block_Expected);
  Block *block = define_block(body, label);
  if (_cursor.peek().is_punct(Punct::LParen)) {
    parse_parenthesized([&] {
      const Token name = expect(Category::ValueId, NullaryError::Value_Expected);
      expect_punct(Punct::Colon);
      const ValueClass cls = parse_value_class();
      body.builder.append_block_param(block, define_value(body, name, cls));
    });
  }
  expect_punct(Punct::Colon);
  parse_block_body(body, block, label.location);
}

void Parser::parse_block_body(Body &body, Block *block, const support::SourceLocation &label_location) {
  body.builder.switch_to_block(block);
  // The parser enters blocks in text order, so the locations of a block sit at its id.
  auto &locations = body.locations.emplace_back();
  locations.push_back(label_location);
  while (at_instruction()) {
    locations.push_back(_cursor.peek().location);
    parse_instruction(body);
  }
  locations.push_back(_cursor.peek().location);
  parse_terminator(body, block);
}

void Parser::parse_instruction(Body &body) {
  std::optional<Token> result;
  if (at_value()) {
    result = _cursor.advance();
    expect_punct(Punct::Eq);
  }
  // Leave a bad token unread, so that synchronize() can stop at it if it is define or declare.
  const Token &next = _cursor.peek();
  if (!is_bare_id(next)) throw missing(NullaryError::Operation_Expected);
  const auto opcode = find_opcode_name(next.text);
  if (!opcode) throw ParserError(UnaryError::Operation_Unknown, next.location, next.text);
  const Token name = _cursor.advance();
  if (*opcode != Opcode::Call) parse_operation_instruction(body, result, name, *opcode);
  else if (name.text == opcode_info(*opcode).name) parse_call_instruction(body, result, name);
  else throw ParserError(UnaryError::Suffix_Invalid, name.location, name.text);
}

void Parser::parse_call_instruction(Body &body, const std::optional<Token> &result, const Token &name) {
  const Operand callee = parse_operand();
  std::vector<Operand> args;
  parse_parenthesized_or_empty([&] { args.push_back(parse_operand()); });
  const Attributes attributes = parse_instruction_attributes(Opcode::Call);
  expect_punct(Punct::Colon);
  const Signature signature = parse_function_type();
  if (result && !signature.result.type.bits) throw ParserError(NullaryError::Result_Mismatch, name.location);
  else if (args.size() != signature.params.size()) throw ParserError(NullaryError::Type_Count, name.location);

  const Ref target = operand_ref(body, callee, pointer_class(_module.subtarget.layout));
  std::vector<Ref> refs;
  for (std::size_t i = 0; i < args.size(); ++i)
    refs.push_back(operand_ref(body, args[i], promoted_class(signature.params[i].type, _module.subtarget.layout)));
  const Ref site = body.fn.new_call_site({refs, signature});
  // A call may discard a result listed in its function type.
  const ValueClass cls = result ? *promoted_class(signature.result.type, _module.subtarget.layout) : ValueClass::None;
  append_instruction(body, result, Opcode::Call, cls, {target, site}, attributes.location);
}

void Parser::parse_operation_instruction(Body &body, const std::optional<Token> &result, const Token &name,
                                         Opcode opcode) {
  const std::vector<Operand> operands = parse_operand_list(opcode);
  const Attributes attributes = parse_instruction_attributes(opcode);
  const std::vector<ValueClass> classes = parse_operand_classes();
  expect_punct(Punct::Arrow);
  const auto where = _cursor.peek().location;
  const auto returned = parse_result_class();
  if (returned.has_value() != result.has_value()) throw ParserError(NullaryError::Result_Mismatch, where);
  const ValueClass cls = returned.value_or(ValueClass::None);
  const auto [operation, args] = bind_operands(body, name, opcode, operands, classes, cls, attributes);
  append_instruction(body, result, operation, cls, args, attributes.location);
}

void Parser::parse_comparison(Body &body, Terminator &terminator, Opcode opcode) {
  const Token name = _cursor.advance();
  const std::vector<Operand> operands = parse_operand_list(opcode);
  const std::vector<ValueClass> classes = parse_operand_classes();
  const auto [operation, args] = bind_operands(body, name, opcode, operands, classes, ValueClass::I16, {});
  terminator.comparison = operation;
  terminator.arg = args[0];
  terminator.rhs = args[1];
}

std::vector<Operand> Parser::parse_operand_list(Opcode opcode) {
  std::vector<Operand> ret;
  if (opcode_info(opcode).first_operand != OperandConstraint::None)
    parse_comma_list([&] { ret.push_back(parse_operand()); });
  return ret;
}

std::vector<ValueClass> Parser::parse_operand_classes() {
  expect_punct(Punct::Colon);
  std::vector<ValueClass> ret;
  parse_parenthesized_or_empty([&] { ret.push_back(parse_value_class()); });
  return ret;
}

std::pair<Operation, std::array<Ref, 2>> Parser::bind_operands(Body &body, const Token &name, Opcode opcode,
                                                               std::span<const Operand> operands,
                                                               std::span<const ValueClass> classes, ValueClass cls,
                                                               const Attributes &attributes) {
  const OpcodeInfo &info = opcode_info(opcode);
  const std::size_t arity =
      (info.first_operand != OperandConstraint::None) + (info.second_operand != OperandConstraint::None);
  const auto constraints = info.operand_constraints();
  if (operands.size() != arity) throw ParserError(VerifierErrorCode::Operand_Count, name.location, name.text);
  else if (classes.size() != arity) throw ParserError(NullaryError::Type_Count, name.location);
  else if (info.format == OperationFormat::Alignment && !attributes.alignment)
    throw ParserError(NullaryError::Alignment_Expected, name.location);
  else if (info.format == OperationFormat::Size && !attributes.size)
    throw ParserError(NullaryError::Size_Expected, name.location);
  std::optional<std::string_view> suffix;
  // Skip the period.
  if (name.text.size() > info.name.size()) suffix = name.text.substr(info.name.size() + 1);
  const auto operation =
      make_operation(opcode, suffix, classes.empty() ? ValueClass::I16 : classes.front(), attributes);
  if (!operation) throw ParserError(UnaryError::Suffix_Invalid, name.location, name.text);

  std::array<Ref, 2> args;
  for (std::size_t i = 0; i < arity; ++i) {
    const Token &tok = operands[i].token;
    if (tok.is_category(Category::ValueId)) typed_entry(body, tok, classes[i]);
    else if (classes[i] != operand_class(constraints[i], cls, _module.subtarget.layout, operation->unchecked_type()))
      throw ParserError(UnaryError::Operand_Class, tok.location, tok.text);
    args[i] = operand_ref(body, operands[i], classes[i]);
  }
  return {*operation, args};
}

void Parser::append_instruction(Body &body, const std::optional<Token> &result, Operation operation, ValueClass cls,
                                std::array<Ref, 2> args, const support::SourceLocation &location) {
  const Ref to = result ? define_result(body, *result, cls) : Ref{};
  body.builder.set_current_location(location);
  body.builder.append_instruction({operation, cls, to, args});
}

Attributes Parser::parse_instruction_attributes(Opcode opcode) {
  using namespace bits;
  Attributes ret;
  if (!_cursor.peek().is_punct(Punct::LBrace)) return ret;
  parse_dictionary_attribute([&](AttributeKey key) {
    const OperationFormat format = opcode_info(opcode).format;
    if (key == AttributeKey::Align && (format == OperationFormat::Alignment || format == OperationFormat::Size))
      ret.alignment = parse_alignment();
    else if (key == AttributeKey::Size && format == OperationFormat::Size) ret.size = parse_size();
    else if (key == AttributeKey::Volatile && format == OperationFormat::Memory) ret.memory_flags |= MemFlags::Volatile;
    else if (key == AttributeKey::Loc) ret.location = parse_source_location();
    else return false;
    return true;
  });
  return ret;
}

support::SourceLocation Parser::parse_terminator_location() {
  support::SourceLocation ret;
  if (!_cursor.peek().is_punct(Punct::LBrace)) return ret;
  parse_dictionary_attribute([&](AttributeKey key) {
    if (key != AttributeKey::Loc) return false;
    ret = parse_source_location();
    return true;
  });
  return ret;
}

u32 Parser::parse_alignment() {
  const Token &next = _cursor.peek();
  if (next.category != TokenCategory::IntegerConstant || !std::has_single_bit(next.value) ||
      next.value > std::numeric_limits<u32>::max())
    throw missing(NullaryError::Alignment_Expected);
  return static_cast<u32>(_cursor.advance().value);
}

u32 Parser::parse_size() {
  const Token &next = _cursor.peek();
  if (next.category != TokenCategory::IntegerConstant || next.value > Operation::max_size)
    throw missing(NullaryError::Size_Expected);
  return static_cast<u32>(_cursor.advance().value);
}

support::SourceLocation Parser::parse_source_location() {
  expect_punct(Punct::LBrack);
  const Token file = expect(TokenCategory::StringLiteral, NullaryError::String_Expected);
  expect_punct(Punct::Comma);
  const u32 line = parse_line_or_column();
  expect_punct(Punct::Comma);
  const u32 column = parse_line_or_column();
  expect_punct(Punct::RBrack);
  // Location is zero-based.
  return {_sources.find_or_add(file.string_value()), support::Location{line - 1, column - 1}};
}

u32 Parser::parse_line_or_column() {
  const Token &next = _cursor.peek();
  // An IntegerConstant stores a negative value in two's complement, which exceeds Location::MAX.
  if (next.category != TokenCategory::IntegerConstant || next.value == 0 || next.value > support::Location::MAX)
    throw missing(NullaryError::LineColumn_Expected);
  return static_cast<u32>(_cursor.advance().value);
}

std::optional<ValueClass> Parser::parse_result_class() {
  if (!match_punct(Punct::LParen)) return parse_value_class();
  expect_punct(Punct::RParen);
  return std::nullopt;
}

Signature Parser::parse_function_type() {
  std::vector<AbiParam> params;
  std::optional<std::size_t> named;
  expect_punct(Punct::LParen);
  if (!match_punct(Punct::RParen)) {
    parse_comma_list([&] {
      if (!named && match_punct(Punct::Dot3)) named = params.size();
      else params.push_back(parse_abi_param());
    });
    expect_punct(Punct::RParen);
  }
  expect_punct(Punct::Arrow);
  AbiParam result;
  if (!match_punct(Punct::LParen)) result = parse_result_type();
  else expect_punct(Punct::RParen);
  const auto unnamed = static_cast<u32>(params.size() - named.value_or(params.size()));
  return {_module.arena.copy_array<AbiParam>(params), result, named.has_value(), unnamed};
}

void Parser::parse_terminator(Body &body, Block *block) {
  const Token &next = _cursor.peek();
  const auto op = next.category == TokenCategory::Identifier ? find_terminator_op(next.text) : std::nullopt;
  if (!op) throw missing(NullaryError::Terminator_Expected);
  _cursor.advance();
  Terminator terminator{*op};
  const TerminatorInfo &info = terminator_info(*op);
  if (*op == TerminatorOp::Brif || info.has_cases) {
    const Token &condition = _cursor.peek();
    const auto compare =
        *op == TerminatorOp::Brif && is_bare_id(condition) ? find_opcode_name(condition.text) : std::nullopt;
    if (compare) parse_comparison(body, terminator, *compare);
    else terminator.arg = operand_ref(body, parse_operand(), std::nullopt);
    expect_punct(Punct::Comma);
  } else if (*op == TerminatorOp::Ret && !_cursor.peek().is_punct(Punct::RBrace) &&
             !_cursor.peek().is_punct(Punct::LBrace) && !_cursor.peek().is_category(Category::CaretId)) {
    // Only an attribute dictionary, the closing brace or a block can follow a ret without an operand.
    terminator.arg =
        operand_ref(body, parse_operand(), promoted_class(body.fn.signature.result.type, _module.subtarget.layout));
    if (is_machine_form(_module.form) && match_punct(Punct::Comma))
      terminator.rhs = operand_ref(body, parse_operand(), std::nullopt);
  }
  for (std::size_t i = 0; i < info.successor_count; ++i) {
    if (i > 0) expect_punct(Punct::Comma);
    parse_successor(body, block, i, terminator.successors.emplace_back());
  }
  if (info.has_cases) parse_switch_cases(body, block, terminator);
  body.builder.set_current_location(parse_terminator_location());
  body.builder.set_terminator(terminator);
}

void Parser::parse_switch_cases(Body &body, Block *block, Terminator &terminator) {
  expect_punct(Punct::Comma);
  parse_bracketed_or_empty([&] {
    const Token value = expect(TokenCategory::IntegerConstant, NullaryError::Constant_Expected);
    terminator.case_values.push_back(static_cast<i64>(value.value));
    expect_punct(Punct::Colon);
    const std::size_t index = terminator.successors.size();
    parse_successor(body, block, index, terminator.successors.emplace_back());
  });
}

void Parser::parse_successor(Body &body, Block *from, std::size_t successor_index, BlockCall &call) {
  const Token label = expect(Category::CaretId, NullaryError::Block_Expected);
  call.block = block_entry(body, label).target;
  if (!_cursor.peek().is_punct(Punct::LParen)) return;
  parse_parenthesized([&] {
    if (at_literal()) {
      body.literals.push_back({from, successor_index, call.args.size(), _cursor.advance()});
      call.args.push_back(Ref{});
    } else call.args.push_back(operand_ref(body, parse_operand(), std::nullopt));
  });
}

Operand Parser::parse_operand() {
  if (!at_operand()) throw missing(NullaryError::Operand_Expected);
  Operand ret{_cursor.advance()};
  if (!is_literal(ret.token) && !ret.token.is_keyword(Keyword::Undef)) ret.offset = parse_offset();
  return ret;
}

Ref Parser::operand_ref(Body &body, const Operand &operand, std::optional<ValueClass> cls) {
  const Token &tok = operand.token;
  if (tok.is_category(Category::ValueId))
    return body.fn.new_memory_operand(value_entry(body, tok).target, operand.offset);
  else if (tok.is_category(Category::DollarId))
    return body.fn.new_memory_operand(dollar_ref(body.fn, tok), operand.offset);
  else if (tok.is_keyword(Keyword::Undef)) return undef;
  return body.fn.get_con(operand_con(operand, cls));
}

Ref Parser::dollar_ref(const Function &fn, const Token &tok) {
  constexpr std::string_view slot_prefix = "stack.";
  if (tok.text.starts_with(slot_prefix)) {
    const auto index = bits::from_chars_exact<u32>(tok.text.substr(slot_prefix.size()));
    if (index && *index < fn.stack_slots.size() - 1) return Ref::slot(SlotID{*index + 1});
  } else if (const auto number = find_register(_module.subtarget.layout.arch, tok.text))
    return Ref::reg(RegID{*number});
  throw ParserError(UnaryError::DollarId_Unknown, tok.location, tok.text);
}

Con Parser::operand_con(const Operand &operand, std::optional<ValueClass> cls) {
  const Token &tok = operand.token;
  if (tok.is_category(Category::SymbolRefId))
    return Con{SymbolAddress{_module.names.intern(tok.string_value()), operand.offset}};
  else if (tok.is_keyword(Keyword::Undef)) return Con{Undefined{}};
  return literal_con(tok, cls);
}

i64 Parser::parse_offset() {
  const Token &next = _cursor.peek();
  if (next.has_space()) return 0;
  else if (next.category == TokenCategory::IntegerConstant && next.text.starts_with('-'))
    return static_cast<i64>(_cursor.advance().value);
  else if (!next.is_punct(Punct::Plus)) return 0;
  _cursor.advance();
  const Token &digits = _cursor.peek();
  // An integer above the i64 range turns negative in this cast.
  if (digits.has_space() || digits.category != TokenCategory::IntegerConstant || digits.text.starts_with('-') ||
      static_cast<i64>(digits.value) < 0)
    throw missing(NullaryError::Offset_Expected);
  return static_cast<i64>(_cursor.advance().value);
}

bool Parser::finish(Body &body) {
  bool complete = true;
  const auto report = [&](const ParserErrorCode &error, bts::StringID name, const support::SourceLocation &where) {
    _diag.add_message(where, to_string(error, _module.names.text(name)), Severity::Error);
    complete = false;
  };
  for (const auto &[name, value] : body.values)
    if (!value.defined) report(VerifierErrorCode::Value_Undefined, name, value.first_location);
  for (const auto &[name, block] : body.blocks)
    if (!block.defined) report(UnaryError::Block_Undefined, name, block.first_location);
  if (!complete) return false;
  for (const auto &[from, successor_index, arg_index, literal] : body.literals) {
    BlockCall &call = from->terminator.successors[successor_index];
    const auto &params = call.block->params;
    std::optional<ValueClass> cls;
    if (arg_index < params.size()) cls = body.fn.tmps[params[arg_index].value].cls;
    // Catch here, because synchronize() would pass over text after this function.
    try {
      call.args[arg_index] = body.fn.get_con(literal_con(literal, cls));
    } catch (const ParserError &e) {
      _diag.add_message(e.location, e.what(), Severity::Error);
      complete = false;
    }
  }
  return complete;
}

NameEntry<Ref> &Parser::value_entry(Body &body, const Token &name) {
  const auto [it, added] = body.values.try_emplace(_module.names.intern(name.text));
  // I16 is a placeholder until typed_entry() sets the class.
  if (added) it->second = {.target = body.fn.new_tmp(ValueClass::I16, it->first), .first_location = name.location};
  return it->second;
}

NameEntry<Block *> &Parser::block_entry(Body &body, const Token &label) {
  const auto [it, added] = body.blocks.try_emplace(_module.names.intern(label.text));
  if (added) it->second = {.target = body.fn.new_block(it->first), .first_location = label.location};
  return it->second;
}

NameEntry<Ref> &Parser::typed_entry(Body &body, const Token &name, ValueClass cls) {
  NameEntry<Ref> &entry = value_entry(body, name);
  if (entry.typed && body.fn.tmps[entry.target.index].cls != cls)
    throw ParserError(VerifierErrorCode::Class_Mismatch, name.location, name.text);
  body.builder.set_tmp_class(entry.target, cls);
  entry.typed = true;
  return entry;
}

Ref Parser::define_value(Body &body, const Token &name, ValueClass cls) {
  NameEntry<Ref> &entry = typed_entry(body, name, cls);
  entry.defined = true;
  return entry.target;
}

Ref Parser::define_result(Body &body, const Token &name, ValueClass cls) {
  return name.is_category(Category::ValueId) ? define_value(body, name, cls) : dollar_ref(body.fn, name);
}

Block *Parser::define_block(Body &body, const Token &label) {
  auto &block = block_entry(body, label);
  if (block.defined) throw ParserError(UnaryError::Block_Redefined, label.location, label.text);
  block.defined = true;
  return block.target;
}

bool Parser::at_instruction() {
  const Token &next = _cursor.peek();
  if (is_bare_id(next)) return !find_terminator_op(next.text) && !starts_item(next);
  return at_value();
}

bool Parser::at_operand() {
  const Token &next = _cursor.peek();
  return at_literal() || at_value() || next.is_category(Category::SymbolRefId) || next.is_keyword(Keyword::Undef);
}

bool Parser::at_literal() { return is_literal(_cursor.peek()); }

bool Parser::at_value() {
  const Token &next = _cursor.peek();
  return next.is_category(Category::ValueId) || next.is_category(Category::DollarId);
}

} // namespace pepp::tc::tac::detail
