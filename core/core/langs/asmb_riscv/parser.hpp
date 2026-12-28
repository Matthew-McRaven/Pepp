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
#include <memory>
#include <span>
#include <vector>
#include "core/langs/asmb/parser.hpp"
#include "core/langs/asmb_riscv/ir_lines.hpp"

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

namespace tc {
namespace parser {
// Raw operand as parsed before being converted to IR.
struct RISCVOperand {
  std::shared_ptr<const pepp::tc::expr::Parsed> expression;
  // If true: 0, (x3). If false 0(x3)
  bool comma_before = false;
};

struct RISCVParser : asmb::Parser {
  RISCVParser(AsmbContext &ctx, support::SeekableData &&data, support::SourceFileID file = {});

private:
  Operand parse_argument();
  Operand parse_numeric_argument();
  // A number, symbol, character or expression, as .byte, .half and .word accept.
  Operand parse_literal_argument();
  Operand parse_hex_argument();
  Operand parse_identifier_argument();
  // Every operand written after a mnemonic, each parsed as an expression.
  std::vector<RISCVOperand> parse_operands();
  // Match the parsed operands to one of the valid instruction patterns for that mnemonic.
  IntegerInstruction *match_alternative(const riscv::Mnemonic &entry, std::span<const RISCVOperand> ops);
  // A name may be both an instruction and a macro (e.g., lw). Reports the instruction's error if neither fits.
  MachineIR *parse_instruction(DiagnosticTable &) override;
  // Recursively parse the body of a macro after replacing arguments.
  MachineIR *expand(DiagnosticTable &, const MacroDefinition *definition, std::span<const std::string> args);
  MachineIR *parse_directive(OptionalSymbol symbol) override;
};
} // namespace parser
} // namespace tc
} // namespace pepp
