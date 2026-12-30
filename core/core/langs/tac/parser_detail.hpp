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
#pragma once

#include <algorithm>
#include <array>
#include <concepts>
#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>
#include "core/compile/diagnostic/diagnostic_table.hpp"
#include "core/compile/ir_tac/function.hpp"
#include "core/compile/ir_tac/module.hpp"
#include "core/compile/lex/token_buffer.hpp"
#include "core/langs/tac/lexer.hpp"
#include "core/langs/tac/parser_error.hpp"

// Private to parser*.cpp. Other code calls parse() from parser.hpp.
namespace pepp::tc::tac::detail {
using lex::TokenCategory;
using Cursor = lex::TokenBuffer<Token, Lexer>;

// An integer literal yields an i64 and a float literal a double, unless the class is floating-point. Rejects a float
// literal in an integer class.
Con literal_con(const Token &tok, std::optional<ValueClass> cls);

// Returns true for a bare-id, keywords included.
inline bool is_bare_id(const Token &tok) noexcept {
  return tok.category == TokenCategory::Identifier || tok.is_category(Category::Keyword);
}

// Returns true for define or declare.
inline bool starts_function(const Token &tok) noexcept {
  return tok.is_keyword(Keyword::Define) || tok.is_keyword(Keyword::Declare);
}

// Returns true for define, declare, target or form.
inline bool starts_item(const Token &tok) noexcept {
  return starts_function(tok) || tok.is_keyword(Keyword::Target) || tok.is_keyword(Keyword::Form);
}

enum class AttributeKey : u8 { Align, Byval, Loc, NoInline, Section, SectionFlags, Size, Stack, ThreadLocal, Volatile };

struct AttributeInfo {
  std::string_view name;
  AttributeKey key;
  bool takes_value = true;
};

std::optional<AttributeInfo> find_attribute(std::string_view name) noexcept;

// An operand as written. In an instruction, a literal's class is in the trailing type, after all operands.
struct Operand {
  Token token;
  // Bytes added to the address.
  i64 offset = 0;
};

// Defined in parser_function.cpp.
template <typename T> struct NameEntry;
struct Body;
struct Attributes;
struct Parameter;

// See: grammar.md
class Parser {
public:
  Parser(DiagnosticTable &diag, Module &module, support::SourceFileTable &sources, std::string_view text,
         support::SourceFileID file);

  // <target>? <form>? (<type-def> | <declare> | <data-def> | <function>)*
  void parse_module();

private:
  // The rest of a target, after target.
  void parse_target();
  // The rest of a form, after form.
  void parse_form();
  // The rest of a declaration, after declare.
  void parse_declare();
  // <type-alias> = { <field> (, <field>)* } <dictionary-attribute>?
  void parse_type_def();
  // <element-type> | '[' <decimal-literal> x <element-type> ']'
  Field parse_field();
  // An i or f <data-type>, or a <type-alias>.
  std::variant<DataType, TypeID> parse_element_type();
  // Reads a <type-alias>. Rejects an undefined alias.
  TypeID parse_type_alias();
  // <data-type> <dictionary-attribute>?. Accepts only the key byval.
  AbiParam parse_abi_param();
  // <data-type> | <type-alias>
  AbiParam parse_result_type();
  // Reads <decimal-literal> x after the '[' of an array.
  Token parse_array_length();
  // Returns the null TypeID for an unknown name.
  TypeID find_type(bts::StringID name) const;
  // <symbol-ref-id> = <linkage>? (global | constant) <{ <data-item> (, <data-item>)* }> <dictionary-attribute>?
  // If verify() finds errors, reports them and omits the definition from the Module.
  void parse_data_def();
  // <data-type> <constant> | '[' <decimal-literal> x i8 ']' (zeroinitializer | c <string-literal>)
  DataItem parse_data_item();
  // Reads a constant. Rejects an integer literal that does not fit the data type.
  Con parse_constant(DataType type, ValueClass cls);
  // Reads a symbol. Rejects one already declared or defined in the Module.
  bts::StringID parse_new_symbol();
  // The rest of a definition, after define.
  // <linkage>? <symbol-ref-id> <signature> { <entry-block> <block>* }
  // If finish() or verification fails, reports each error and returns nullptr.
  std::unique_ptr<Function> parse_function();
  // (internal | common | available_externally)?
  Linkage parse_linkage();
  // ( (<param-list> | <type-list>)? ) (-> <result-type>)? (attributes <dictionary-attribute>)?
  // Returns no parameters for a <type-list>, which only the machine forms accept.
  std::vector<Parameter> parse_signature(Function &fn);
  // Returns false for a key other than section or section_flags.
  bool parse_section_attribute(AttributeKey key, Section &section);
  // Reads '[' <stack-slot> (, <stack-slot>)* ']'.
  void parse_stack_slots(Function &fn);
  // '[' <decimal-literal> , <decimal-literal> (, <decimal-literal>)? ']'
  StackSlot parse_stack_slot();
  // Returns the size or offset of a stack slot.
  template <std::integral T> T parse_slot_bytes();
  // Throws if the section fails is_valid().
  void check_section(const Section &section, const support::SourceLocation &location) const;
  // (-> <result-type>)?. Without an arrow, the result type has zero bits.
  AbiParam parse_signature_result();
  // <caret-id> : <instruction>* <terminator>
  void parse_entry_block(Body &body, std::span<const Parameter> params);
  // <caret-id> <block-arg-list>? : <instruction>* <terminator>
  void parse_block(Body &body);
  // <instruction>* <terminator>
  void parse_block_body(Body &body, Block *block, const support::SourceLocation &label_location);
  // (<result> =)? <operation> <operand-list>? <dictionary-attribute>? : <trailing-type>
  // (<result> =)? call <operand> '(' <operand-list>? ')' <dictionary-attribute>? : <function-type>
  void parse_instruction(Body &body);
  // The rest of the call form, after call.
  void parse_call_instruction(Body &body, const std::optional<Token> &result, const Token &name);
  // The rest of the other form, after the operation.
  void parse_operation_instruction(Body &body, const std::optional<Token> &result, const Token &name, Opcode opcode);
  // Reads <operation> <operand-list> : '(' <value-class> (, <value-class>)* ')' after brif.
  void parse_comparison(Body &body, Terminator &terminator, Opcode opcode);
  // Reads <operand-list>, or nothing for an operation without operands.
  std::vector<Operand> parse_operand_list(Opcode opcode);
  // : '(' (<value-class> (, <value-class>)*)? ')'
  std::vector<ValueClass> parse_operand_classes();
  // Rejects a wrong number of operands or classes, a constant of the wrong class, a missing attribute and a wrong
  // suffix. Callers must pass the class of the result.
  std::pair<Operation, std::array<Ref, 2>> bind_operands(Body &body, const Token &name, Opcode opcode,
                                                         std::span<const Operand> operands,
                                                         std::span<const ValueClass> classes, ValueClass cls,
                                                         const Attributes &attributes);
  // Also defines the result, if there is one.
  void append_instruction(Body &body, const std::optional<Token> &result, Operation operation, ValueClass cls,
                          std::array<Ref, 2> args, const support::SourceLocation &location);
  // Accepts align only on alloc and blit, size only on blit, and volatile only on a load or store.
  Attributes parse_instruction_attributes(Opcode opcode);
  // <dictionary-attribute>?. Accepts only loc.
  support::SourceLocation parse_terminator_location();
  u32 parse_alignment();
  // Reads a byte count below 2^24.
  u32 parse_size();
  // '[' <string-literal> , <integer-literal> , <integer-literal> ']'
  support::SourceLocation parse_source_location();
  // Reads a one-based line or column.
  u32 parse_line_or_column();
  // <value-class> | '(' ')'. Returns nullopt for '(' ')'.
  std::optional<ValueClass> parse_result_class();
  // <function-type>
  Signature parse_function_type();
  // Also sets the terminator.
  void parse_terminator(Body &body, Block *block);
  // <caret-id> ('(' <operand-list> ')')?
  void parse_successor(Body &body, Block *from, std::size_t successor_index, BlockCall &call);
  // Reads ',' and a bracketed list of <integer-literal> ':' <successor> cases.
  void parse_switch_cases(Body &body, Block *block, Terminator &terminator);
  // (<value-id> | <dollar-id> | <symbol-ref-id>) <offset>? | <integer-literal> | <float-literal> | 'undef'
  Operand parse_operand();
  // Converts a literal in the class, if any, but gives no class to a value.
  Ref operand_ref(Body &body, const Operand &operand, std::optional<ValueClass> cls);
  // The operand must be a symbol, undef or a literal.
  Con operand_con(const Operand &operand, std::optional<ValueClass> cls);
  // Returns the register or stack slot of a <dollar-id>. Rejects one missing from the target or the function.
  Ref dollar_ref(const Function &fn, const Token &tok);
  // Returns the offset attached to the name just read (e.g., @a-4), or 0 if there is none.
  i64 parse_offset();
  // Reports undefined values and blocks, or else fills in literal successor arguments. Returns false after any error.
  bool finish(Body &body);

  // Returns the entry for the name, creating it on first sight.
  NameEntry<Ref> &value_entry(Body &body, const Token &name);
  NameEntry<Block *> &block_entry(Body &body, const Token &label);
  // Gives the value a class. Rejects a class that differs from an earlier one.
  NameEntry<Ref> &typed_entry(Body &body, const Token &name, ValueClass cls);
  Ref define_value(Body &body, const Token &name, ValueClass cls);
  // Defines a value, or returns the register written by an instruction.
  Ref define_result(Body &body, const Token &name, ValueClass cls);
  // Rejects a second definition.
  Block *define_block(Body &body, const Token &label);

  // Returns a data type and its promoted class.
  std::pair<DataType, ValueClass> parse_data_type();
  ValueClass parse_value_class();

  bool at_instruction();
  bool at_operand();
  bool at_literal();
  // Returns true before the name of a value, register or stack slot.
  bool at_value();
  // Only a definition starts with a symbol or type alias followed by '='.
  bool at_definition();
  // Each returns null and consumes nothing if the next token differs.
  const Token *match_punct(Punct p);
  const Token *match_keyword(Keyword keyword);
  void expect_punct(Punct p);
  void expect_keyword(Keyword keyword);
  Token expect_bare_id();
  Token expect(TokenCategory category, NullaryError error);
  Token expect(Category category, NullaryError error) { return expect(lex::category_of(category), error); }
  // <item> (, <item>)*
  template <typename Item> void parse_comma_list(Item &&item);
  // '(' <item> (, <item>)* ')'
  template <typename Item> void parse_parenthesized(Item &&item);
  // '(' (<item> (, <item>)*)? ')'
  template <typename Item> void parse_parenthesized_or_empty(Item &&item);
  // '[' (<item> (, <item>)*)? ']'
  template <typename Item> void parse_bracketed_or_empty(Item &&item);
  // '(' (<item> (, <item>)* (, ...)? | ...)? ')'. Returns true if the list ends with '...'.
  template <typename Item> bool parse_param_list(Item &&item);
  // { <attribute-entry> (, <attribute-entry>)* }. The callback reads any value and returns false to reject the key.
  template <typename Value> void parse_dictionary_attribute(Value &&value);
  ParserError missing(NullaryError error);
  // Skip to the next define, declare, or type or data definition.
  void synchronize();

  DiagnosticTable &_diag;
  Module &_module;
  support::SourceFileTable &_sources;
  Lexer _lexer;
  Cursor _cursor;
  // The names of the Module's declarations and definitions.
  std::unordered_set<bts::StringID, bts::handle_hash<bts::StringID>> _symbols;
  std::unordered_map<bts::StringID, TypeID, bts::handle_hash<bts::StringID>> _types;
};

template <typename Item> void Parser::parse_comma_list(Item &&item) {
  do item();
  while (match_punct(Punct::Comma));
}

template <typename Item> void Parser::parse_parenthesized(Item &&item) {
  expect_punct(Punct::LParen);
  parse_comma_list(item);
  expect_punct(Punct::RParen);
}

template <typename Item> void Parser::parse_parenthesized_or_empty(Item &&item) {
  expect_punct(Punct::LParen);
  if (match_punct(Punct::RParen)) return;
  parse_comma_list(item);
  expect_punct(Punct::RParen);
}

template <typename Item> void Parser::parse_bracketed_or_empty(Item &&item) {
  expect_punct(Punct::LBrack);
  if (match_punct(Punct::RBrack)) return;
  parse_comma_list(item);
  expect_punct(Punct::RBrack);
}

template <typename Item> bool Parser::parse_param_list(Item &&item) {
  expect_punct(Punct::LParen);
  if (match_punct(Punct::RParen)) return false;
  bool variadic = false;
  do {
    variadic = match_punct(Punct::Dot3) != nullptr;
    if (!variadic) item();
  } while (!variadic && match_punct(Punct::Comma));
  expect_punct(Punct::RParen);
  return variadic;
}

template <typename Value> void Parser::parse_dictionary_attribute(Value &&value) {
  expect_punct(Punct::LBrace);
  std::vector<std::string_view> keys;
  do {
    const Token key = expect_bare_id();
    if (std::ranges::contains(keys, key.text))
      throw ParserError(UnaryError::Attribute_Duplicate, key.location, key.text);
    keys.push_back(key.text);
    const auto attribute = find_attribute(key.text);
    if (!attribute || attribute->takes_value) expect_punct(Punct::Eq);
    if (!attribute || !value(attribute->key)) throw ParserError(UnaryError::Attribute_Unknown, key.location, key.text);
  } while (match_punct(Punct::Comma));
  expect_punct(Punct::RBrace);
}

} // namespace pepp::tc::tac::detail
