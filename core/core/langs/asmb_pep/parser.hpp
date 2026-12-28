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
#include <span>
#include <vector>
#include "core/arch/pepx/asmb/pep10.hpp"
#include "core/arch/pepx/asmb/pep_dialect.hpp"
#include "core/langs/asmb/parser.hpp"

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

namespace tc {
namespace parser {
struct PepParser : asmb::Parser {
  PepParser(AsmbContext &ctx, support::SeekableData &&data, const pep::Dialect &dialect = pep::pep10::dialect(),
            support::SourceFileID file = {});

private:
  Operand parse_argument();
  Operand parse_numeric_argument();
  // A number, symbol, character or expression, as .BYTE and .WORD accept.
  Operand parse_literal_argument();
  Operand parse_hex_argument();
  Operand parse_identifier_argument();
  std::vector<ExpressionResult> parse_operands();
  MachineIR *match_alternative(const pep::MnemonicMap::value_type &entry, std::span<const ExpressionResult> ops);
  // Always treats a name containing @ as a macro.
  MachineIR *parse_instruction(DiagnosticTable &) override;
  MachineIR *expand(DiagnosticTable &, const MacroDefinition *definition, std::span<const std::string> args);
  MachineIR *parse_directive(OptionalSymbol symbol) override;

  const pep::Dialect *_dialect;
};

// If macro_comments and definitions, list each .MACRO definition as comment lines.
std::vector<MachineIR *> flatten_macros(AsmbContext &ctx, std::span<MachineIR *const> program, bool macro_comments,
                                        bool definitions = false);
} // namespace parser
} // namespace tc
} // namespace pepp
