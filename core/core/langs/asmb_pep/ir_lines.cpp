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

#include "core/langs/asmb_pep/ir_lines.hpp"
#include "core/compile/ir_machine/attr_symbol.hpp"
#include "core/compile/ir_machine/line_base.hpp"
#include "core/langs/asmb_pep/ir_visitor.hpp"
#include "core/macros.hpp"

std::optional<u64> pepp::tc::asmb_pep::InstructionLine::object_code_size(u64) const {
  return pep::size_in_bytes(*instruction.row);
}

int pepp::tc::asmb_pep::InstructionLine::type() const { return TYPE; }

pepp::tc::asmb_pep::AnnotateDirective::AnnotateDirective(Which which, Argument arg) : which(which), argument(arg) {}

const pepp::tc::AAttribute *pepp::tc::asmb_pep::AnnotateDirective::attribute(int type) const {
  if (type == Argument::TYPE) return &argument;
  else return MachineIR::attribute(type);
}

int pepp::tc::asmb_pep::AnnotateDirective::type() const { return TYPE; }

bool pepp::tc::asmb_pep::defines_symbol(const MachineIR &line) {
  auto sym = line.attribute(SymbolDeclaration::TYPE);
  return sym != nullptr;
}
