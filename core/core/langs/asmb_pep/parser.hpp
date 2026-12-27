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
#include <deque>
#include <memory>
#include <optional>
#include <span>
#include <stack>
#include <string>
#include <vector>
#include "core/arch/pepx/asmb/pep10.hpp"
#include "core/arch/pepx/asmb/pep_dialect.hpp"
#include "core/compile/macro/macro_registry.hpp"
#include "core/compile/macro/macro_replacement.hpp"
#include "core/compile/source/seekable.hpp"
#include "core/langs/asmb/conditionals.hpp"
#include "core/langs/asmb/context.hpp"
#include "core/langs/asmb/expression_operand.hpp"
#include "core/langs/asmb/ir_program.hpp"
#include "core/langs/asmb/macros.hpp"
#include "core/langs/asmb/parser_error.hpp"
#include "core/langs/asmb/streamer.hpp"

/*
 * N= { <argument>, <directive>, <expr_arg>, <expression>, <instruction>, <line>, <statement> }
 * T= { HEX, DECICMAL, COMMA, EMPTY, IDENTIFIER, SYMBOL, DOT, PLUS, MINUS}
 * P= the productions
 *   1. <argument> -> <integer> | IDENTIFIER | STRING | CHAR
 *   2  <expr_arg> -> <integer> | IDENTIFIER
 *      <integer> -> HEX | DECIMAL | (PLUS | MINUS) DECIMAL
 *   3. <expression> -> <expr_arg> (PLUS | MINUS) expr_arg
 *   4. <instruction> -> IDENTIFIER [(<expression> | <argument>) [COMMA IDENTIFIER]]
 *   5. <directive> -> DOT <argument>
 *   6. <macro> - > MACRO <argument> (COMMA ARGUMENT)*
 *   7. <line> -> (<directive> | <instruction> | <macro>) [COMMENT]
 *   8. <statement> -> [SYMBOL] [COMMENT | <line>] EMPTY
 * S= <statement>
 */
namespace pepp {

namespace core::symbol {
class LeafTable;
}
namespace tc {
namespace lex {
class PepLexer;
}
class DiagnosticTable;
namespace parser {
struct PepParser {
  PepParser(AsmbContext &ctx, support::SeekableData &&data, const pep::Dialect &dialect = pep::pep10::dialect(),
            support::SourceFileID file = {});

  // Returns the lines this call appends to the context. A later append invalidates the view.
  std::span<MachineIR *const> parse(DiagnosticTable &);

private:
  using OptionalSymbol = std::optional<std::shared_ptr<pepp::core::symbol::Entry>>;
  Operand parse_argument();
  Operand parse_numeric_argument();
  // A number, symbol, character or expression, as .BYTE and .WORD accept.
  Operand parse_literal_argument();
  Operand parse_hex_argument();
  Operand parse_identifier_argument();
  std::vector<ExpressionResult> parse_operands();
  MachineIR *match_alternative(const pep::MnemonicMap::value_type &entry, std::span<const ExpressionResult> ops);
  // An instruction or a macro instantiation. Names containing @ are always treated as macros.
  MachineIR *parse_instruction(DiagnosticTable &);
  // The name of this line's location counter, created on first use.
  std::string location_counter();
  MachineIR *expand(DiagnosticTable &, const MacroDefinition *definition, std::span<const std::string> args);
  MachineIR *parse_directive(OptionalSymbol symbol);
  MachineIR *parse_line(DiagnosticTable &, OptionalSymbol symbol);
  MachineIR *parse_statement(DiagnosticTable &);
  // Parse the rest of the top lexer's text. Append each line to the given vector, or to the streamer if there is none.
  void parse_statements(DiagnosticTable &diag, std::vector<MachineIR *> *lines);

  void synchronize();
  // Returns an error at the matched tokens.
  asmb::ParserError error(asmb::ParserErrorCode code, std::string_view argument = {});
  // Returns an Expression_Invalid error at the expression parser's location.
  asmb::ParserError error(const expr::Error &err);

  lex::AsmbCursor &active_cursor() { return *_lexer_stack.top().second; }
  lex::PepLexer &active_lexer() { return *_lexer_stack.top().first; }
  std::stack<std::pair<std::shared_ptr<lex::PepLexer>, std::shared_ptr<lex::AsmbCursor>>> _lexer_stack;
  // Owns each macro expansion's body for its lexer. A deque keeps each string's address stable.
  std::deque<std::string> _expansion_text;
  // The outermost macro instantiation being parsed. Report diagnostics from its expansion here.
  std::optional<support::SourceLocation> _instantiation_location;
  // Indexed by the value of an ExpressionPlaceholder token. Each nested statement has its own ExpressionScope.
  std::vector<ExpressionResult> _expressions;
  std::shared_ptr<pepp::core::symbol::LeafTable> _symtab;
  AsmbContext &_ctx;
  StreamerBase _streamer;
  std::shared_ptr<pepp::tc::MacroRegistry> _macros;
  const pep::Dialect *_dialect;

  MacroCounters _counters;
  Conditionals _conditionals;
  // Depth of conditionals opened outside the current macro body.
  std::size_t _conditional_floor = 0;
  // The location counter (`.`) of the line being parsed, if used on the current line.
  std::shared_ptr<pepp::core::symbol::Entry> _location_counter;
  MacroCapture _macro_capture;
};

// If macro_comments and definitions, list each .MACRO definition as comment lines.
std::vector<MachineIR *> flatten_macros(AsmbContext &ctx, std::span<MachineIR *const> program, bool macro_comments,
                                        bool definitions = false);
} // namespace parser
} // namespace tc
} // namespace pepp
