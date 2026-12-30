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

namespace pepp::tc {
struct MachineIR;
struct EmptyLine;
struct CommentLine;
struct SymbolLine;
struct AlignDirective;
struct LiteralDirective;
struct BlockDirective;
struct EquateDirective;
struct SectionDirective;
struct OrgDirective;
struct ConditionalDirective;
struct FileDirective;
struct LocDirective;
struct SizeDirective;
struct InlineMacroDefinition;
struct MacroInstantiation;
} // namespace pepp::tc

namespace pepp::tc::asmb_riscv {
struct IntegerInstruction;
struct SymbolDirective;
struct OptionDirective;
struct AttributeDirective;
struct IdentDirective;
struct CommonDirective;
struct IRVisitor {
  virtual void visit(const EmptyLine *) = 0;
  virtual void visit(const SymbolLine *) = 0;
  virtual void visit(const CommentLine *) = 0;
  virtual void visit(const IntegerInstruction *) = 0;
  virtual void visit(const AlignDirective *) = 0;
  virtual void visit(const LiteralDirective *) = 0;
  virtual void visit(const BlockDirective *) = 0;
  virtual void visit(const EquateDirective *) = 0;
  virtual void visit(const SectionDirective *) = 0;
  virtual void visit(const OrgDirective *) = 0;
  virtual void visit(const ConditionalDirective *) = 0;
  virtual void visit(const FileDirective *) = 0;
  virtual void visit(const LocDirective *) = 0;
  virtual void visit(const SizeDirective *) = 0;
  virtual void visit(const SymbolDirective *) = 0;
  virtual void visit(const OptionDirective *) = 0;
  virtual void visit(const AttributeDirective *) = 0;
  virtual void visit(const IdentDirective *) = 0;
  virtual void visit(const CommonDirective *) = 0;
  virtual void visit(const InlineMacroDefinition *) = 0;
  virtual void visit(const MacroInstantiation *) = 0;
  void accept(const MachineIR *line);
};
void accept(IRVisitor &visitor, const MachineIR *line);

} // namespace pepp::tc::asmb_riscv
