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
#include <map>
#include <memory>
#include <span>
#include <string>
#include <string_view>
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
namespace pepp::tc::asmb_riscv {
// Raw operand as parsed before being converted to IR.
struct Operand {
  std::shared_ptr<const pepp::tc::expr::Parsed> expression;
  // If true: 0, (x3). If false 0(x3)
  bool comma_before = false;
};

struct Parser : asmb::Parser {
  Parser(asmb::Context &ctx, support::SeekableData &&data, support::SourceFileID file = {});

private:
  // Every operand after a mnemonic, each parsed as an expression.
  std::vector<Operand> parse_operands();
  // Match the parsed operands to one of the valid instruction patterns for that mnemonic.
  IntegerInstruction *match_alternative(const riscv::Mnemonic &entry, std::span<const Operand> ops);
  // A name may be both an instruction and a macro (e.g., lw). Reports the instruction's error if neither fits.
  MachineIR *parse_instruction(DiagnosticTable &) override;
  MachineIR *parse_directive(core::symbol::Entry *symbol) override;
  // Parse `.section NAME [, FLAGS [, TYPE [, ENTRY_SIZE]]]`.
  MachineIR *parse_section(core::symbol::Entry *symbol);
  struct AttributeTag {
    // The name as written, or the tag in decimal.
    std::string_view name;
    u64 tag;
  };
  // Accepts a name or an integer.
  AttributeTag parse_attribute_tag();
  // Parse `.attribute TAG, VALUE`.
  MachineIR *parse_attribute(core::symbol::Entry *symbol);
  // Parse `.comm NAME, SIZE[, ALIGNMENT]`.
  MachineIR *parse_common(core::symbol::Entry *symbol);
  // Parse `.equ NAME, VALUE`, or `.equ VALUE` after a symbol declaration.
  MachineIR *parse_equate(core::symbol::Entry *symbol);
  // Parse `.ident "TEXT"`.
  MachineIR *parse_ident(core::symbol::Entry *symbol);
  // Parse `.option NAME`.
  MachineIR *parse_option(core::symbol::Entry *symbol);
  // Parse `.type NAME, TYPE`.
  MachineIR *parse_type(core::symbol::Entry *symbol);
  // Return a line selecting a section by its name alone.
  SectionDirective *select_section(std::string_view name);

  // The first flags given to each section.
  std::map<std::string, SectionFlags, std::less<>> _section_flags;
};
} // namespace pepp::tc::asmb_riscv
