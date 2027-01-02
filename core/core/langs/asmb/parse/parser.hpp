/*
 * Copyright (c) 2025-2026 J. Stanley Warford, Matthew McRaven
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

#include <cstddef>
#include <optional>
#include <span>
#include <stack>
#include <string>
#include <string_view>
#include <vector>
#include "core/compile/ir_machine/line/directive.hpp"
#include "core/langs/asmb/context.hpp"
#include "core/langs/asmb/parse/conditionals.hpp"
#include "core/langs/asmb/parse/expression_operand.hpp"
#include "core/langs/asmb/parse/lexer.hpp"
#include "core/langs/asmb/parse/parser_error.hpp"

namespace pepp::core::symbol {
class Entry;
} // namespace pepp::core::symbol

namespace pepp::tc {
class DiagnosticTable;
struct InlineMacroDefinition;
struct MacroDefinition;
} // namespace pepp::tc

namespace pepp::tc::asmb {

// Syntax and target facts that differ between the assemblers.
struct ParserOptions {
  LexerOptions lexer;
  // The default type must be as wide as an address.
  expr::Options expressions;
  // Warn about a declared symbol longer than this many characters.
  std::optional<std::size_t> max_symbol_length = std::nullopt;
};

// The base of the assembler parsers. A derived parser reads the directives and instructions of its target.
class Parser {
public:
  virtual ~Parser();
  Parser(const Parser &) = delete;
  Parser &operator=(const Parser &) = delete;

  // Returns the lines this call appends to the context. A later append invalidates the view.
  std::span<MachineIR *const> parse(DiagnosticTable &);

protected:
  Parser(Context &ctx, support::SeekableData &&data, ParserOptions options, support::SourceFileID file);

  // Parse a directive with special syntax or semantics for the target. Returns nullptr to try the shared directives,
  // and throws to reject the name or its arguments. The name is upper case, and the symbol is null unless the line
  // declares one.
  virtual MachineIR *parse_target_directive(std::string_view name, core::symbol::Entry *symbol) = 0;
  // Returns nullptr if the line does not start with an identifier. For an unknown name, throws or returns nullptr.
  virtual MachineIR *parse_instruction(DiagnosticTable &) = 0;
  MachineIR *parse_literal(LiteralDirective::Which width);

  // parser_macro.cpp defines the macro members.
  // Expands a macro. If an instruction shares its name, pass the operand error to throw if the macro fails too.
  MachineIR *parse_macro_instantiation(DiagnosticTable &, const std::string &macro, std::string_view written_name,
                                       Tokens::TokenIndex arguments_start,
                                       const std::optional<ParseError> &operand_error);

  // Consumes the line up to any comment, and returns its comma-separated arguments.
  std::vector<std::string> split_remaining_arguments();
  // Like split_remaining_arguments(), but the arguments start at an earlier token.
  std::vector<std::string> split_arguments_after(Tokens::TokenIndex start);
  // Returns nullptr without consuming anything if no expression starts here.
  ExpressionResult parse_expression();
  // Adds each identifier in the expression to the symbol table.
  Operand lower(const expr::Parsed &expression);
  // Returns an empty operand if there is no argument. When evaluated is false, symbols are not added to symtab.
  Operand parse_argument(bool evaluated = true);
  // The parse_*_argument functions below throw a ParseError for a missing or mistyped argument.
  Operand parse_numeric_argument();
  // Also rejects a value wider than an address.
  Operand parse_hex_argument();
  Operand parse_identifier_argument();
  // The argument must come from parse_identifier_argument().
  core::symbol::Entry *entry_of(const Operand &identifier);
  // Returns an integer constant. No separator ends it, so an expression could consume the next argument.
  u32 parse_integer_constant();
  // The view is valid until active_tokens() releases the string's token.
  std::string_view parse_string_argument();
  // Like string_operand(), with the numeric escapes of the lexer options.
  String decode_string(std::string_view text);
  // Returns the value of an argument, or throws the given error if a symbol in it is not yet a constant.
  expr::Value constant_value(const Operand &arg, NullaryError not_constant);
  // Returns an error at the matched tokens.
  ParseError error(ParseErrorCode code, std::string_view argument = {});
  // Returns an Expression_Invalid error at the expression parser's location.
  ParseError error(const expr::Error &err);

  // The lexer for the text being parsed, either the source or a macro body expanded within it.
  Tokens &active_tokens() { return _inputs.top().tokens; }
  Lexer &active_lexer() { return _inputs.top().lexer; }

  Context &_ctx;

private:
  // The source, or a macro body expanded within it.
  // Must not move, since the tokens refer to the lexer.
  struct Input {
    Input(support::SeekableData &&data, const LexerOptions &options, support::SourceFileID file,
          std::optional<support::SourceLocation> instantiation_location = std::nullopt);
    Lexer lexer;
    Tokens tokens;
    // One per input, so that a macro body's .ELSE and .ENDIF match only its own .IF.
    Conditionals conditionals;
    // The outermost macro instantiation's location, or empty for the source. Report an expansion's diagnostics there.
    std::optional<support::SourceLocation> instantiation_location;
  };

  Conditionals &active_conditionals() { return _inputs.top().conditionals; }
  // Like lower(), but adds no identifier to the symbol table.
  Operand lower_unevaluated(const expr::Parsed &expression);
  u8 address_size() const { return _options.expressions.default_type.bits / 8; }
  // Throws if an immediate is wider than an address, since immediate_value() would truncate it.
  void check_address_width(const Operand &integer);
  // The name of this line's location counter, created on first use.
  std::string location_counter();
  MachineIR *parse_statement(DiagnosticTable &);
  // Returns nullptr if the line does not start with a symbol declaration. Otherwise, parse the declaration, and define
  // + return the synbol.
  core::symbol::Entry *parse_symbol_declaration(DiagnosticTable &);
  // Returns nullptr if neither a directive nor an instruction is next.
  MachineIR *parse_directive_or_instruction(DiagnosticTable &, core::symbol::Entry *symbol);
  // Returns nullptr if the line does not start with a directive. Throws for an unknown name.
  MachineIR *parse_directive(core::symbol::Entry *symbol);
  // Directives shared by the assemblers.
  MachineIR *parse_ascii();
  MachineIR *parse_block();
  MachineIR *parse_org();
  MachineIR *parse_if();
  MachineIR *parse_elseif();
  MachineIR *parse_else();
  MachineIR *parse_endif();
  // Parse `.file [NUMBER] NAME`. Reject the directory and MD5 operands added by GNU as for DWARF 5.
  MachineIR *parse_file();
  // Parse `.loc FILE LINE [COLUMN]`. Reject the options of GNU as (e.g., is_stmt).
  MachineIR *parse_loc();
  // Parse `.size NAME, EXPRESSION`.
  MachineIR *parse_size();
  // Parse a .MACRO line. The parser reads the body from the lines that follow.
  MachineIR *parse_macro_definition();
  // Always throws, since parse_macro_body() consumes the .ENDM of every definition.
  MachineIR *parse_endm();
  // Parse the rest of the active input, and return its lines.
  std::vector<MachineIR *> parse_statements(DiagnosticTable &);
  // Consume an untaken group up to the next line which may end the skip.
  void skip_untaken_group();
  // Accepts a number, symbol, character or expression.
  Operand parse_literal_argument();
  // Returns true for a nonzero condition. Evaluate conditions while parsing, since they choose which lines to parse.
  bool condition_holds(const Operand &arg);
  // Consume a definition's body through the line of its .ENDM, then register the macro.
  void parse_macro_body(DiagnosticTable &, InlineMacroDefinition &definition);
  // Substitutes the arguments into a macro's body, and returns the instantiation holding its parsed lines.
  MachineIR *expand(DiagnosticTable &, const MacroDefinition *definition, std::span<const std::string> args);
  // Skip to the end of the line, and release the skipped tokens.
  void synchronize();
  // Returns the location of the matched tokens. In a macro expansion, returns the outermost instantiation's location.
  support::SourceLocation diagnostic_location();
  // Returns the outermost instantiation's location in a macro expansion, otherwise the given location.
  support::SourceLocation diagnostic_location(const support::SourceLocation &location);

  const ParserOptions _options;
  std::stack<Input> _inputs;
  // The location counter (`.`) of the line being parsed. Null until the line uses it.
  core::symbol::Entry *_location_counter = nullptr;
};

} // namespace pepp::tc::asmb
