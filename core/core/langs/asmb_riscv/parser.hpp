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
#include <deque>
#include <memory>
#include <optional>
#include <span>
#include <stack>
#include <string>
#include <utility>
#include <vector>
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
#include "core/langs/asmb_riscv/ir_lines.hpp"
#include "core/langs/asmb_riscv/lexer.hpp"

/*
 * N= { <statement>, <line>, <instruction>, <directive>, <mem_arg>, <operand> }
 * T= { INTEGER, IDENTIFIER, SYMBOL_DECL, DOT_CMD, COMMENT, EMPTY, STRING, CHAR }
 *    REGISTER ⊂ IDENTIFIER (valid x0–x31 register, arch or ABI name)
 *    Literal tokens: COMMA=",", LPAREN="(", RPAREN=")"
 * P= the productions
 *   1. <mem_arg>     → INTEGER LPAREN REGISTER RPAREN
 *   2. <operand>     → REGISTER | INTEGER | IDENTIFIER | STRING | CHAR | <mem_arg>
 *   3. <instruction> → IDENTIFIER <operands>  -- operand pattern is mnemonic-driven:
 *      R-type:        REGISTER COMMA REGISTER COMMA REGISTER
 *      I-arith/shift: REGISTER COMMA REGISTER COMMA INTEGER
 *      I-load / S:    REGISTER COMMA <mem_arg>
 *      B-type:        REGISTER COMMA REGISTER COMMA <operand>
 *      U-type:        REGISTER COMMA INTEGER
 *      J-type:        REGISTER COMMA <operand>
 *      pseudo:        (<operand> (COMMA <operand>)*)?
 *   4. <directive>   → DOT_CMD (<operand> (COMMA <operand>)*)?
 *   5. <line>        → (<instruction> | <directive>) [COMMENT]
 *   6. <statement>   → [COMMENT | SYMBOL_DECL <line> | SYMBOL_DECL [COMMENT]] EMPTY
 * S= <statement>
 */
namespace pepp {

namespace core::symbol {
class LeafTable;
}
namespace tc {
namespace expr {
struct Parsed;
}

class DiagnosticTable;
namespace parser {
// Raw operand as parsed before being converted to IR.
struct RISCVOperand {
  std::shared_ptr<const pepp::tc::expr::Parsed> expression;
  // If true: 0, (x3). If false 0(x3)
  bool comma_before = false;
};

struct RISCVParser {
  RISCVParser(AsmbContext &ctx, support::SeekableData &&data, support::SourceFileID file = {});

  // Returns the lines this call appends to the context. A later append invalidates the view.
  std::span<MachineIR *const> parse(DiagnosticTable &);

private:
  using OptionalSymbol = std::optional<std::shared_ptr<pepp::core::symbol::Entry>>;
  Operand parse_argument();
  Operand parse_numeric_argument();
  // A number, symbol, character or expression, as .byte, .half and .word accept.
  Operand parse_literal_argument();
  Operand parse_hex_argument();
  Operand parse_identifier_argument();
  // Every operand written after a mnemonic, each parsed as an expression.
  std::vector<RISCVOperand> parse_operands();
  // Match the parsed operands to one of the valid instruction patterns for that mnemonic.
  pepp::tc::IntegerInstruction *match_alternative(const riscv::Mnemonic &entry, std::span<const RISCVOperand> ops);
  // The name at the start of a line may be an instruction, a macro, or both (e.g., `lw rd, offset(rs)` is an
  // instruction, while `lw rd, symbol` is a macro). First try to match a valid operand pattern. Failing that, match a
  // macro. If at least one instruction uses the mnemonic, report the instruction's errors. Returns nullptr if the name
  // is neither.
  pepp::tc::MachineIR *parse_instruction(DiagnosticTable &);
  // Recursively parse the body of a macro after replacing arguments.
  pepp::tc::MachineIR *expand(DiagnosticTable &, const MacroDefinition *definition, std::span<const std::string> args);
  pepp::tc::MachineIR *parse_directive(OptionalSymbol symbol);
  pepp::tc::MachineIR *parse_line(DiagnosticTable &, OptionalSymbol symbol);
  pepp::tc::MachineIR *parse_statement(DiagnosticTable &);
  // Parse the rest of the top lexer's text. Append each line to the given vector, or to the streamer if there is none.
  void parse_statements(DiagnosticTable &, std::vector<MachineIR *> *lines);

  void synchronize();
  // Returns an error at the matched tokens.
  asmb::ParserError error(asmb::ParserErrorCode code, std::string_view argument = {});
  // Returns an Expression_Invalid error at the expression parser's location.
  asmb::ParserError error(const expr::Error &err);

  // The lexer for the text being parsed, either the source or a macro body expanded within it.
  lex::AsmbCursor &active_cursor() { return *_lexer_stack.top().second; }
  pepp::langs::RISCVLexer &active_lexer() { return *_lexer_stack.top().first; }
  std::stack<std::pair<std::shared_ptr<pepp::langs::RISCVLexer>, std::shared_ptr<lex::AsmbCursor>>> _lexer_stack;
  // Owns each macro expansion's body for its lexer. A deque keeps each string's address stable.
  std::deque<std::string> _expansion_text;
  // The outermost macro instantiation being parsed. Report diagnostics from its expansion here.
  std::optional<support::SourceLocation> _instantiation_location;
  // Indexed by the value of an ExpressionPlaceholder token. Each nested statement has its own ExpressionScope.
  std::vector<ExpressionResult> _expressions;
  std::shared_ptr<pepp::core::symbol::LeafTable> _symtab;
  AsmbContext &_ctx;
  StreamerBase _streamer;
  std::shared_ptr<MacroRegistry> _macros;
  MacroCounters _counters;
  MacroCapture _macro_capture;
  // The location counter (`.`) of the line being parsed, created on first use.
  std::shared_ptr<pepp::core::symbol::Entry> _location_counter;
  Conditionals _conditionals;
  // Depth of conditionals opened outside the current macro body.
  std::size_t _conditional_floor = 0;
};
} // namespace parser
} // namespace tc
} // namespace pepp
