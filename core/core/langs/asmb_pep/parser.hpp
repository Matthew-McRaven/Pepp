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
#include "core/langs/asmb/parse/parser.hpp"

namespace pepp::tc::asmb_pep {
// Reads the instructions and directives of a Pep dialect. asmb::Parser reads the statement around them.
// <instruction> ::= <identifier> [<expression> [, <addressing-mode>]]
struct Parser : asmb::Parser {
  Parser(asmb::Context &ctx, support::SeekableData &&data, const pep::Dialect &dialect = pep::pep10::dialect(),
         support::SourceFileID file = {});

private:
  std::vector<asmb::ExpressionResult> parse_operands();
  MachineIR *match_alternative(const pep::MnemonicMap::value_type &entry, std::span<const asmb::ExpressionResult> ops);
  // Always treats a name containing @ as a macro.
  MachineIR *parse_instruction(DiagnosticTable &) override;
  MachineIR *parse_target_directive(std::string_view name, core::symbol::Entry *symbol) override;
  // Parse `.SECTION "NAME", "FLAGS"`.
  MachineIR *parse_section();

  const pep::Dialect *_dialect;
};

// If macro_comments and definitions, list each .MACRO definition as comment lines.
std::vector<MachineIR *> flatten_macros(asmb::Context &ctx, std::span<MachineIR *const> program, bool macro_comments,
                                        bool definitions = false);
} // namespace pepp::tc::asmb_pep
