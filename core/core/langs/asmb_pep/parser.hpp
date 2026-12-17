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
#include "core/compile/ir_value/symbolic.hpp"
#include "core/compile/macro/macro_registry.hpp"
#include "core/compile/macro/macro_replacement.hpp"
#include "core/langs/asmb/conditionals.hpp"
#include "core/langs/asmb/expression_operand.hpp"
#include "core/langs/asmb/macros.hpp"
#include "core/compile/source/seekable.hpp"
#include "core/langs/asmb/ir_program.hpp"

/*
 * N= { <argument>, <expr_arg>, <expression>, <instruction>, <line>, <pseudo>, <statement> }
 * T= { HEX, DECICMAL, COMMA, EMPTY, IDENTIFIER, SYMBOL, DOT, PLUS, MINUS}
 * P= the productions
 *   1. <argument> -> <integer> | IDENTIFIER | STRING | CHAR
 *   2  <expr_arg> -> <integer> | IDENTIFIER
 *      <integer> -> HEX | DECIMAL | (PLUS | MINUS) DECIMAL
 *   3. <expression> -> <expr_arg> (PLUS | MINUS) expr_arg
 *   4. <instruction> -> IDENTIFIER [(<expression> | <argument>) [COMMA IDENTIFIER]]
 *   5. <pseudo> -> DOT <argument>
 *   6. <macro> - > MACRO <argument> (COMMA ARGUMENT)*
 *   7. <line> -> (<pseudo> | <instruction> | <macro>) [COMMENT]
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
  PepParser(support::SeekableData &&data, std::shared_ptr<pepp::tc::MacroRegistry> reg,
            const pep::Dialect &dialect = pep::pep10::dialect());

  IRProgram parse(DiagnosticTable &);
  std::shared_ptr<pepp::core::symbol::LeafTable> symbol_table() const;

private:
  using OptionalSymbol = std::optional<std::shared_ptr<pepp::core::symbol::Entry>>;
  std::shared_ptr<pepp::ast::IRValue> argument();
  std::shared_ptr<pepp::ast::IRValue> numeric_argument();
  // A number, symbol, or character, as .BYTE and .WORD accept.
  std::shared_ptr<pepp::ast::IRValue> literal_argument();
  std::shared_ptr<pepp::ast::IRValue> hex_argument();
  std::shared_ptr<pepp::ast::Symbolic> identifier_argument();
  std::vector<ExpressionResult> mnemonic_operands();
  std::shared_ptr<LinearIR> match_alternative(const pep::MnemonicMap::value_type &entry,
                                              std::span<const ExpressionResult> ops);
  // An instruction or a macro instantiation. Names containing @ are always treated as macros.
  std::shared_ptr<LinearIR> mnemonic(DiagnosticTable &);
  // The name of this line's location counter, created on first use.
  std::string location_counter();
  std::shared_ptr<LinearIR> expand(DiagnosticTable &, std::shared_ptr<const MacroDefinition> definition,
                                   std::vector<std::string> args);
  std::shared_ptr<LinearIR> pseudo(OptionalSymbol symbol);
  std::shared_ptr<LinearIR> line(DiagnosticTable &, OptionalSymbol symbol);
  // Reports warnings at the root location if one is given, otherwise at the symbol.
  std::shared_ptr<LinearIR> statement(DiagnosticTable &, std::optional<support::LocationInterval> root_loc);
  // Body which actually does the parsing until the top lexer in _lexer_stack is exhausted.
  // If root_loc is nullopt, the location from the PepParserError and underlying IR will be left untouched.
  // Otherwise, all "source" locations will be updated to point to root_loc.
  IRProgram do_parse(DiagnosticTable &diag, std::optional<support::LocationInterval> root_loc);

  void synchronize();

  lex::AsmbCursor &active_cursor() { return *_lexer_stack.top().second; }
  lex::PepLexer &active_lexer() { return *_lexer_stack.top().first; }
  std::stack<std::pair<std::shared_ptr<lex::PepLexer>, std::shared_ptr<lex::AsmbCursor>>> _lexer_stack;
  std::shared_ptr<lex::PepLexer> _root_lexer;
  // Owns each macro expansion's body for its lexer. A deque keeps each string's address stable.
  std::deque<std::string> _expansion_text;
  // The expressions read by the statements being parsed, one scope per nested statement.
  ExpressionCache _expressions;
  std::shared_ptr<pepp::core::symbol::LeafTable> _symtab;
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
IRProgram flatten_macros(IRProgram const &program, bool macro_comments, bool definitions = false);
} // namespace parser
} // namespace tc
} // namespace pepp
