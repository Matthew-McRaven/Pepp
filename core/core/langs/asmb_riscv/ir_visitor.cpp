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

#include "ir_visitor.hpp"
#include "core/compile/ir_machine/line/base.hpp"
#include "core/compile/ir_machine/line/comment.hpp"
#include "core/compile/ir_machine/line/directive.hpp"
#include "core/compile/ir_machine/line/empty.hpp"
#include "core/compile/ir_machine/line/macro.hpp"
#include "core/compile/ir_machine/line/symbol.hpp"
#include "core/langs/asmb_riscv/ir_lines.hpp"

void pepp::tc::asmb_riscv::accept(IRVisitor &visitor, const MachineIR *line) {
  using Type = MachineIR::Type;
  switch (line->type()) {
  case EmptyLine::TYPE: visitor.visit(static_cast<const EmptyLine *>(line)); break;
  case CommentLine::TYPE: visitor.visit(static_cast<const CommentLine *>(line)); break;
  case SymbolLine::TYPE: visitor.visit(static_cast<const SymbolLine *>(line)); break;
  case IntegerInstruction::TYPE: visitor.visit(static_cast<const IntegerInstruction *>(line)); break;
  case AlignDirective::TYPE: visitor.visit(static_cast<const AlignDirective *>(line)); break;
  case LiteralDirective::TYPE: visitor.visit(static_cast<const LiteralDirective *>(line)); break;
  case BlockDirective::TYPE: visitor.visit(static_cast<const BlockDirective *>(line)); break;
  case EquateDirective::TYPE: visitor.visit(static_cast<const EquateDirective *>(line)); break;
  case SectionDirective::TYPE: visitor.visit(static_cast<const SectionDirective *>(line)); break;
  case OrgDirective::TYPE: visitor.visit(static_cast<const OrgDirective *>(line)); break;
  case ConditionalDirective::TYPE: visitor.visit(static_cast<const ConditionalDirective *>(line)); break;
  case FileDirective::TYPE: visitor.visit(static_cast<const FileDirective *>(line)); break;
  case LocDirective::TYPE: visitor.visit(static_cast<const LocDirective *>(line)); break;
  case SizeDirective::TYPE: visitor.visit(static_cast<const SizeDirective *>(line)); break;
  case SymbolDirective::TYPE: visitor.visit(static_cast<const SymbolDirective *>(line)); break;
  case OptionDirective::TYPE: visitor.visit(static_cast<const OptionDirective *>(line)); break;
  case AttributeDirective::TYPE: visitor.visit(static_cast<const AttributeDirective *>(line)); break;
  case IdentDirective::TYPE: visitor.visit(static_cast<const IdentDirective *>(line)); break;
  case CommonDirective::TYPE: visitor.visit(static_cast<const CommonDirective *>(line)); break;
  case InlineMacroDefinition::TYPE: visitor.visit(static_cast<const InlineMacroDefinition *>(line)); break;
  case MacroInstantiation::TYPE: visitor.visit(static_cast<const MacroInstantiation *>(line)); break;
  default: throw std::logic_error("Unknown IR line type");
  }
}

void pepp::tc::asmb_riscv::IRVisitor::accept(const MachineIR *line) {
  return pepp::tc::asmb_riscv::accept(*this, line);
}
