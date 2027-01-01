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
#include <memory>
#include <optional>
#include <span>
#include <stack>
#include <string>
#include <string_view>
#include <vector>
#include "core/compile/ir_machine/line/directive.hpp"
#include "core/compile/macro/macro_replacement.hpp"
#include "core/langs/asmb/conditionals.hpp"
#include "core/langs/asmb/context.hpp"
#include "core/langs/asmb/expression_operand.hpp"
#include "core/langs/asmb/lexer.hpp"
#include "core/langs/asmb/macros.hpp"
#include "core/langs/asmb/parser_error.hpp"
#include "core/langs/asmb/streamer.hpp"

namespace pepp::core::symbol {
class Entry;
class SymbolTable;
} // namespace pepp::core::symbol

namespace pepp::tc {
class DiagnosticTable;
class MacroTable;
} // namespace pepp::tc

namespace pepp::tc::asmb {

// Syntax and target facts that differ between the assemblers.
struct Options {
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
  Parser(Context &ctx, support::SeekableData &&data, Options options, support::SourceFileID file);

  // Returns nullptr if the line does not start with a directive. The symbol is null unless the line declares one.
  virtual MachineIR *parse_directive(core::symbol::Entry *symbol) = 0;
  // Returns nullptr if the line does not start with an identifier. For an unknown name, throws or returns nullptr.
  virtual MachineIR *parse_instruction(DiagnosticTable &) = 0;
  // Directives shared by the assemblers. A function taking a symbol throws if the line declares one.
  MachineIR *parse_ascii();
  MachineIR *parse_literal(LiteralDirective::Which width);
  MachineIR *parse_block();
  MachineIR *parse_org(core::symbol::Entry *symbol);
  MachineIR *parse_if(core::symbol::Entry *symbol);
  MachineIR *parse_elseif(core::symbol::Entry *symbol);
  MachineIR *parse_else(core::symbol::Entry *symbol);
  MachineIR *parse_endif(core::symbol::Entry *symbol);
  // Parse `.file NUMBER NAME`. Reject the directory and MD5 operands added by GNU as for DWARF 5.
  MachineIR *parse_file(core::symbol::Entry *symbol);
  // Parse `.loc FILE LINE [COLUMN]`. Reject the options of GNU as (e.g., is_stmt).
  MachineIR *parse_loc(core::symbol::Entry *symbol);
  // Parse `.size NAME, EXPRESSION`.
  MachineIR *parse_size(core::symbol::Entry *symbol);
  // Parse a .MACRO line. The parser captures the body from the lines that follow.
  MachineIR *parse_macro_definition();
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
  // Returns an empty operand if there is no argument.
  Operand parse_argument();
  // The parse_*_argument functions below throw a ParseError for a missing or mistyped argument.
  Operand parse_numeric_argument();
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
  std::shared_ptr<core::symbol::SymbolTable> _symtab;
  std::shared_ptr<MacroTable> _macros;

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
  u8 address_size() const { return _options.expressions.default_type.bits / 8; }
  // The name of this line's location counter, created on first use.
  std::string location_counter();
  MachineIR *parse_line(DiagnosticTable &, core::symbol::Entry *symbol);
  MachineIR *parse_statement(DiagnosticTable &);
  // Parse the rest of the active input. Append each line to the given vector, or to the streamer if there is none.
  void parse_statements(DiagnosticTable &, std::vector<MachineIR *> *lines);
  // Consume the lines of an untaken group, stopping before a directive which may end the skip.
  void skip_untaken_group();
  // Accepts a number, symbol, character or expression.
  Operand parse_literal_argument();
  // Returns true for a nonzero condition. Evaluate conditions while parsing, since they choose which lines to parse.
  bool condition_holds(const Operand &arg);
  // Substitutes the arguments into a macro's body, and returns the instantiation holding its parsed lines.
  MachineIR *expand(DiagnosticTable &, const MacroDefinition *definition, std::span<const std::string> args);
  // Skip to the end of the line after an error.
  void synchronize();
  // Returns the location of the matched tokens. In a macro expansion, returns the outermost instantiation's location.
  support::SourceLocation diagnostic_location();
  // Returns the outermost instantiation's location in a macro expansion, otherwise the given location.
  support::SourceLocation diagnostic_location(const support::SourceLocation &location);

  const Options _options;
  StreamerBase _streamer;
  std::stack<Input> _inputs;
  MacroCounters _counters;
  MacroCapture _macro_capture;
  // The location counter (`.`) of the line being parsed. Null until the line uses it.
  core::symbol::Entry *_location_counter = nullptr;
};

} // namespace pepp::tc::asmb
