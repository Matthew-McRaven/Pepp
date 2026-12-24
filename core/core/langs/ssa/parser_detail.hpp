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
#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>
#include "core/compile/diagnostic/diagnostic_table.hpp"
#include "core/compile/lex/token_buffer.hpp"
#include "core/compile/ir_ssa/builder.hpp"
#include "core/compile/ir_ssa/function.hpp"
#include "core/compile/ir_ssa/module.hpp"
#include "core/langs/ssa/lexer.hpp"
#include "core/langs/ssa/parser_error.hpp"

// Only the parser*.cpp files include this header. Other code includes parser.hpp and calls parse().
namespace pepp::tc::ssa::detail {
using lex::TokenCategory;
using NullaryError = ParserError::NullaryError;
using UnaryError = ParserError::UnaryError;
using Cursor = lex::TokenBuffer<Token, Lexer>;

// Returns the constant denoted by a literal in a class. An integer literal yields an i64 and a float literal a double,
// unless the class is floating-point. Rejects a float literal in an integer class.
Con literal_con(const Token &tok, std::optional<ValueClass> cls);

// Returns true for a bare-id, keywords included.
inline bool is_bare_id(const Token &tok) noexcept {
  return tok.category == TokenCategory::Ident || tok.is_category(Category::Keyword);
}

// Returns true for the keyword that starts a function's declaration or definition.
inline bool starts_function(const Token &tok) noexcept {
  return tok.is_keyword(Keyword::Define) || tok.is_keyword(Keyword::Declare);
}

// Returns true for a keyword starting a target, form, declaration or function definition.
inline bool starts_item(const Token &tok) noexcept {
  return starts_function(tok) || tok.is_keyword(Keyword::Target) || tok.is_keyword(Keyword::Form);
}

// A key accepted in an attribute dictionary.
enum class AttributeKey : u8 { Align, Byval, Loc, Section, SectionFlags, Size, ThreadLocal, Volatile };

struct AttributeInfo {
  std::string_view name;
  AttributeKey key;
  bool takes_value = true;
};

// Returns the table entry for an attribute name, or nullopt for an unknown name.
std::optional<AttributeInfo> find_attribute(std::string_view name) noexcept;

// A value or block name seen in the function being read. A Ref is an index, so a use before the definition needs no
// rewriting.
template <typename T> struct NameEntry {
  T target{};
  bool defined = false;
  // Set once a definition or trailing type gives the value its class. Block entries never set it.
  bool typed = false;
  support::SourceLocation first_location;
};

// A literal argument of a jump, converted once the class of its parameter is known.
struct LiteralArgument {
  Block *from;
  // Indexes into Jump::targets and BlockCall::args.
  std::size_t target, index;
  Token literal;
};

// A partly read function. Its names and literals may depend on later text (e.g., a value used before its definition).
struct Body {
  Function &fn;
  Builder builder;
  std::unordered_map<std::string_view, NameEntry<Ref>> values{};
  std::unordered_map<std::string_view, NameEntry<Block *>> blocks{};
  std::vector<LiteralArgument> literals{};
  // Indexed by Block::id. Each entry locates the block's label, instructions and jump, in that order.
  std::vector<std::vector<support::SourceLocation>> locations{};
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
  // In bytes.
  std::optional<u32> size;
  MemFlags memory_flags{};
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
  Parser(DiagnosticTable &diag, Module &module, support::SourceFileTable &sources, std::string_view text,
         support::SourceFileID file);

  // <target>? <form>? (<type-def> | <declare> | <data-def> | <function>)*
  void read_module();

private:
  // The rest of a target, after target.
  void target();
  // The rest of a form, after form.
  void form();
  // The rest of a declaration, after declare.
  void declare();
  // <type-alias> = { <field> (, <field>)* } <dictionary-attribute>?
  void type_definition();
  // <element-type> | '[' <decimal-literal> x <element-type> ']'
  Field field();
  // An i or f <data-type>, or a <type-alias>.
  std::variant<DataType, TypeID> element_type();
  // Reads a <type-alias> and returns its aggregate type. Rejects an undefined alias.
  TypeID type_alias();
  // <data-type> <dictionary-attribute>?. Accepts only the key byval.
  AbiParam abi_param();
  // <data-type> | <type-alias>
  AbiParam result_type();
  // Reads <decimal-literal> x after the '[' of an array, and returns the literal.
  Token array_length();
  // Returns the type with the name, or the null TypeID if there is none.
  TypeID find_type(bts::StringID name) const;
  // <symbol-ref-id> = <linkage>? (global | constant) <{ <data-item> (, <data-item>)* }> <dictionary-attribute>?
  // If verify() finds an error, reports each error and does not add the definition to the Module.
  void data_definition();
  // <data-type> <constant> | '[' <decimal-literal> x i8 ']' (zeroinitializer | c <string-literal>)
  DataItem data_item();
  // Reads a constant. Rejects an integer literal that does not fit the data type.
  Con data_value(DataType type, ValueClass cls);
  // Reads the symbol of a declaration or definition. Rejects a symbol already declared or defined in the Module.
  bts::StringID new_symbol();
  // The rest of a definition, after define.
  // <linkage>? <symbol-ref-id> <signature> { <entry-block> <block>* }
  // If finish() fails or the function breaks a rule, reports each error and returns nullptr.
  std::unique_ptr<Function> function();
  // (internal | common)?
  Linkage linkage();
  // ( <param-list>? ) (-> <result-type>)? (attributes <dictionary-attribute>)?
  std::vector<Parameter> signature(Function &fn);
  // Stores the string following section or section_flags in the Section. Returns false for any other key.
  bool section_attribute(AttributeKey key, Section &section);
  // (-> <result-type>)?. Without an arrow, the result type has zero bits.
  AbiParam signature_result();
  // <caret-id> : <instruction>* <terminator>
  void entry_block(Body &body, std::span<const Parameter> params);
  // <caret-id> <block-arg-list>? : <instruction>* <terminator>
  void block(Body &body);
  // <instruction>* <terminator>
  void block_body(Body &body, Block *block, const support::SourceLocation &label_location);
  // (<value-id> =)? <operation> <operand-list> <dictionary-attribute>? : <trailing-type>
  // (<value-id> =)? call <operand> '(' <operand-list>? ')' <dictionary-attribute>? : <function-type>
  void instruction(Body &body);
  // The rest of the call form, after call.
  void call_instruction(Body &body, const std::optional<Token> &result, const Token &name);
  // The rest of the other form, after the operation.
  void operation_instruction(Body &body, const std::optional<Token> &result, const Token &name, Op op);
  // Reads <operation> <operand-list> : '(' <value-class> (, <value-class>)* ')' after brif into the jump's comparison.
  void comparison(Body &body, Jump &jump, Op op);
  // Reads <operand-list>, or nothing for an operation without operands.
  std::vector<Operand> operand_list(Op op);
  // : '(' (<value-class> (, <value-class>)*)? ')'
  std::vector<ValueClass> operand_classes();
  // Returns the Operation named by the token and a Ref per operand, with each constant converted in its operand's
  // class. Rejects a wrong number of operands or classes, a constant of the wrong class, a missing attribute and a
  // wrong suffix. Callers must pass the class of the result.
  std::pair<Operation, std::array<Ref, 2>> bind_operands(Body &body, const Token &name, Op op,
                                                         std::span<const Operand> operands,
                                                         std::span<const ValueClass> classes, ValueClass cls,
                                                         const Attributes &attributes);
  // Defines the result, if there is one, then places the instruction with the source location.
  void place(Body &body, const std::optional<Token> &result, Operation operation, ValueClass cls,
             std::array<Ref, 2> args, const support::SourceLocation &location);
  // Reads the attribute dictionary, if present. Only alloc accepts align, only blit accepts size, and only a load or
  // store accepts volatile.
  Attributes instruction_attributes(Op op);
  u32 alignment();
  // Reads a byte count below 2^24.
  u32 size();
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
  void successor(Body &body, Block *from, std::size_t target, BlockCall &call);
  // Reads ',' and a bracketed list of <integer> ':' <successor> cases, and appends each case value and target to the
  // jump.
  void cases(Body &body, Block *block, Jump &jump);
  // <value-id> | <symbol-ref-id> (('+' | '-') <decimal-literal>)? | <integer-literal> | <float-literal> | 'undef'
  Operand read_operand();
  // Returns the operand's Ref, without giving a value a class. Converts a literal in the class, if there is one.
  Ref operand_ref(Body &body, const Operand &operand, std::optional<ValueClass> cls);
  // Returns the constant denoted by a symbol, undef or literal operand.
  Con operand_con(const Operand &operand, std::optional<ValueClass> cls);
  // Reads the offset attached to the symbol just read (e.g., @a+4, @a-4). Returns 0 if there is none.
  i64 offset();
  // If a value or block is undefined, reports each one and returns false. Otherwise fills in the literal jump
  // arguments, and returns false if one cannot be converted.
  bool finish(Body &body);

  // Returns the entry for the name, creating it on first sight.
  NameEntry<Ref> &value_entry(Body &body, const Token &name);
  NameEntry<Block *> &block_entry(Body &body, const Token &label);
  // Gives the value a class and returns its entry. Rejects a class that differs from an earlier one.
  NameEntry<Ref> &typed_entry(Body &body, const Token &name, ValueClass cls);
  // Gives the value a class, marks it as defined and returns its Ref.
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
  // Returns true if the next token is a symbol or a type alias and '=' follows it, since only a definition starts that
  // way.
  bool at_definition();
  std::optional<Token> match_punct(Punct p);
  std::optional<Token> match_keyword(Keyword keyword);
  void expect_punct(Punct p);
  void expect_keyword(Keyword keyword);
  Token expect_bare_id();
  Token expect(TokenCategory category, NullaryError error);
  Token expect(Category category, NullaryError error) { return expect(lex::category_of(category), error); }
  // <item> (, <item>)*
  template <typename Item> void comma_list(Item &&item);
  // '(' <item> (, <item>)* ')'
  template <typename Item> void parenthesized(Item &&item);
  // '(' (<item> (, <item>)*)? ')'
  template <typename Item> void parenthesized_or_empty(Item &&item);
  // '[' (<item> (, <item>)*)? ']'
  template <typename Item> void bracketed_or_empty(Item &&item);
  // '(' (<item> (, <item>)* (, ...)? | ...)? ')'. Returns true if the list ends with '...'.
  template <typename Item> bool param_list(Item &&item);
  // { <attribute-entry> (, <attribute-entry>)* }. The callback reads any value and returns false to reject the key.
  template <typename Value> void dictionary(Value &&value);
  ParserError missing(NullaryError error);
  // Skip to the next define, declare, or type or data definition.
  void synchronize();

  DiagnosticTable &_diag;
  Module &_module;
  support::SourceFileTable &_sources;
  Lexer _lexer;
  Cursor _cursor;
  // The names of the Module's declarations and definitions.
  std::unordered_set<bts::StringID, handle_hash<bts::StringID>> _symbols;
};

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

template <typename Item> void Parser::bracketed_or_empty(Item &&item) {
  expect_punct(Punct::LBrack);
  if (match_punct(Punct::RBrack)) return;
  comma_list(item);
  expect_punct(Punct::RBrack);
}

template <typename Item> bool Parser::param_list(Item &&item) {
  expect_punct(Punct::LParen);
  if (match_punct(Punct::RParen)) return false;
  bool variadic = false;
  do {
    variadic = match_punct(Punct::Dot3).has_value();
    if (!variadic) item();
  } while (!variadic && match_punct(Punct::Comma));
  expect_punct(Punct::RParen);
  return variadic;
}

template <typename Value> void Parser::dictionary(Value &&value) {
  expect_punct(Punct::LBrace);
  std::vector<std::string_view> keys;
  do {
    const Token key = expect_bare_id();
    if (std::ranges::contains(keys, key.text))
      throw ParserError(UnaryError::Attribute_Repeated, key.text, key.location);
    keys.push_back(key.text);
    const auto attribute = find_attribute(key.text);
    if (!attribute || attribute->takes_value) expect_punct(Punct::Eq);
    if (!attribute || !value(attribute->key)) throw ParserError(UnaryError::Attribute_Unknown, key.text, key.location);
  } while (match_punct(Punct::Comma));
  expect_punct(Punct::RBrace);
}

} // namespace pepp::tc::ssa::detail
