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
#include "core/langs/asmb/streamer.hpp"
#include "core/langs/asmb_pep/ir_lines.hpp"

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
  PepParser(AsmbContext &ctx, support::SeekableData &&data, const pep::Dialect &dialect = pep::pep10::dialect(),
            support::SourceFileID file = {});

  // Returns the lines appended to the context by this call. Appending more lines to the context invalidates the view.
  std::span<LinearIR *const> parse(DiagnosticTable &);

private:
  // One macro instantiation being parsed.
  struct Expansion {
    // Where errors in the expansion are reported.
    support::SourceLocation root;
    IRProgram lines;
  };
  using OptionalSymbol = std::optional<std::shared_ptr<pepp::core::symbol::Entry>>;
  Operand argument();
  Operand numeric_argument();
  // A number, symbol, or character, as .BYTE and .WORD accept.
  Operand literal_argument();
  Operand hex_argument();
  Operand identifier_argument();
  std::vector<ExpressionResult> mnemonic_operands();
  LinearIR *match_alternative(const pep::MnemonicMap::value_type &entry, std::span<const ExpressionResult> ops);
  // An instruction or a macro instantiation. Names containing @ are always treated as macros.
  LinearIR *mnemonic(DiagnosticTable &);
  // The name of this line's location counter, created on first use.
  std::string location_counter();
  LinearIR *expand(DiagnosticTable &, const MacroDefinition *definition, std::span<const std::string> args);
  LinearIR *pseudo(OptionalSymbol symbol);
  LinearIR *line(DiagnosticTable &, OptionalSymbol symbol);
  // Reports warnings at the root location if one is given, otherwise at the symbol.
  LinearIR *statement(DiagnosticTable &, std::optional<support::SourceLocation> root_loc);
  // Parse until the top lexer in _lexer_stack is exhausted. If an expansion is given, collect its lines and report
  // errors at its instantiation. Otherwise, append the lines to the streamer.
  void do_parse(DiagnosticTable &diag, Expansion *expansion);

  void synchronize();

  lex::AsmbCursor &active_cursor() { return *_lexer_stack.top().second; }
  lex::PepLexer &active_lexer() { return *_lexer_stack.top().first; }
  std::stack<std::pair<std::shared_ptr<lex::PepLexer>, std::shared_ptr<lex::AsmbCursor>>> _lexer_stack;
  // Owns each macro expansion's body for its lexer. A deque keeps each string's address stable.
  std::deque<std::string> _expansion_text;
  // The expressions read by the statements being parsed, one scope per nested statement.
  ExpressionCache _expressions;
  std::shared_ptr<pepp::core::symbol::LeafTable> _symtab;
  AsmbContext &_ctx;
  Streamer<PepInstruction> _streamer;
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
IRProgram flatten_macros(AsmbContext &ctx, std::span<LinearIR *const> program, bool macro_comments,
                         bool definitions = false);
} // namespace parser
} // namespace tc
} // namespace pepp
