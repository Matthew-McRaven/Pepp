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

#include "core/langs/asmb_riscv/text_format.hpp"
#include <fmt/format.h>
#include <fmt/ranges.h>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>
#include "core/arch/riscv/isa/rv_base.hpp"
#include "core/compile/ir_machine/attr_comment.hpp"
#include "core/compile/ir_machine/attr_symbol.hpp"
#include "core/compile/ir_machine/line_comment.hpp"
#include "core/compile/ir_machine/line_directive.hpp"
#include "core/compile/ir_machine/line_empty.hpp"
#include "core/compile/ir_machine/line_macro.hpp"
#include "core/compile/ir_machine/line_symbol.hpp"
#include "core/compile/macro/macro_table.hpp"
#include "core/langs/asmb/macros.hpp"
#include "core/langs/asmb_riscv/ir_lines.hpp"
#include "core/langs/asmb_riscv/ir_visitor.hpp"
#include "core/text/ascii.hpp"
#include "core/text/escaping.hpp"

std::string pepp::tc::asmb_riscv::format_as_columns(const std::string &col0, const std::string &col1,
                                                    const std::string &col2, const std::string &col3) {
  using O = FormatOptions;
  const auto formatted =
      fmt::format("{:<{}}{:<{}}{:<{}}{}", col0, O::col0_width,
                  col1.size() >= O::col1_width ? col1 + " " : col1, O::col1_width, col2, O::col2_width, col3);
  return bits::rtrimmed(formatted);
}

namespace {
using namespace pepp::tc;
using pepp::tc::asmb_riscv::IntegerInstruction;
constexpr auto numeric_escapes = bits::NumericEscapes::Gas;

// RISC-V comments run to end of line after '#', per the lexer's line_comment_leader.
std::string comment_of(const MachineIR *line) {
  if (auto maybe = line->typed_attribute<Comment>(); maybe) return fmt::format("#{}", maybe->value);
  return "";
}
std::string symbol_of(const MachineIR *line) {
  if (auto maybe = line->typed_attribute<SymbolDeclaration>(); maybe) return std::string{maybe->entry->name} + ":";
  return "";
}
std::string imm_of(const IntegerInstruction *line) { return to_string(line->imm); }
// A FENCE packs its two orderings into the immediate, so read the immediate as an integer.
u32 imm_value_of(const IntegerInstruction *line) {
  const auto *immediate = std::get_if<asmb::Immediate>(&line->imm);
  return immediate ? static_cast<u32>(immediate->value) : 0;
}

// Architectural names (x0..x31) rather than ABI names.
// TODO: remember which of the two the user actually wrote.
std::string_view reg(u8 n) { return riscv::xname(n); }

// Respect descriptor's declared order rather than assuming it is fixed.
std::string operands_of(const IntegerInstruction *line) {
  using D = riscv::Operand::Destination;
  using OT = riscv::Operand::Type;
  const auto &desc = line->mnemonic.mn;
  const auto ops = desc.operands();
  std::string out;
  for (std::size_t i = 0; i < ops.size(); ++i) {
    std::string text;
    switch (ops[i].destination) {
    case D::RD: text = reg(line->rd); break;
    // RS is the lone source of a two-operand pseudo, which the parser stores as rs1.
    case D::RS: [[fallthrough]];
    case D::RS1: text = reg(line->rs1); break;
    case D::RS2: text = reg(line->rs2); break;
    case D::IMM: [[fallthrough]];
    case D::SHAMT: text = imm_of(line); break;
    // A fence packs both orderings into the immediate: pred at imm[7:4], succ at imm[3:0].
    case D::PRED: text = riscv::fence_ordering_name((imm_value_of(line) >> 4) & 0xF); break;
    case D::SUCC: text = riscv::fence_ordering_name(imm_value_of(line) & 0xF); break;
    case D::Invalid: continue;
    }
    // If any op needs parens, surround it now.
    out += ops[i].type == OT::ParenthesizedRegister ? fmt::format("({})", text) : text;
    // Insert trailing separator if needed.
    if (i + 1 < ops.size() && desc.comma_after(i)) out += ", ";
  }
  return out;
}

} // namespace

namespace pepp::tc::asmb_riscv {
struct SourceVisitor : public IRVisitor {
  std::string text;
  void visit(const EmptyLine *) override;
  void visit(const CommentLine *) override;
  void visit(const SymbolLine *) override;
  void visit(const IntegerInstruction *) override;
  void visit(const AlignDirective *) override;
  void visit(const LiteralDirective *) override;
  void visit(const BlockDirective *) override;
  void visit(const EquateDirective *) override;
  void visit(const SectionDirective *) override;
  void visit(const OrgDirective *) override;
  void visit(const ConditionalDirective *) override;
  void visit(const FileDirective *) override;
  void visit(const LocDirective *) override;
  void visit(const SizeDirective *) override;
  void visit(const SymbolDirective *) override;
  void visit(const OptionDirective *) override;
  void visit(const AttributeDirective *) override;
  void visit(const IdentDirective *) override;
  void visit(const CommonDirective *) override;
  void visit(const InlineMacroDefinition *) override;
  void visit(const MacroInstantiation *) override;
};
} // namespace pepp::tc::asmb_riscv

void pepp::tc::asmb_riscv::SourceVisitor::visit(const EmptyLine *) { text = ""; }

void pepp::tc::asmb_riscv::SourceVisitor::visit(const CommentLine *line) {
  text = format_as_columns(fmt::format("#{}", line->comment.value), "", "", "");
}

void pepp::tc::asmb_riscv::SourceVisitor::visit(const SymbolLine *line) {
  text = format_as_columns(std::string{line->symbol.entry->name} + ":", "", "", ::comment_of(line));
}

void pepp::tc::asmb_riscv::SourceVisitor::visit(const IntegerInstruction *line) {
  text =
      format_as_columns(::symbol_of(line), std::string{line->mnemonic.name}, ::operands_of(line), ::comment_of(line));
}

void pepp::tc::asmb_riscv::SourceVisitor::visit(const AlignDirective *line) {
  // RISC-V spells the two alignment forms separately rather than inferring from the argument.
  const auto dot = line->which == AlignDirective::Which::Pow2 ? ".p2align" : ".balign";
  text = format_as_columns(::symbol_of(line), dot, line->argument.string(), ::comment_of(line));
}

void pepp::tc::asmb_riscv::SourceVisitor::visit(const LiteralDirective *line) {
  std::string dot = "";
  using Which = LiteralDirective::Which;
  switch (line->which) {
  case Which::ASCII: dot = ".ascii"; break;
  case Which::Byte1: dot = ".byte"; break;
  case Which::Byte2: dot = ".half"; break;
  case Which::Byte4: dot = ".word"; break;
  case Which::Address2: throw std::logic_error("Invalid LiteralDirective kind");
  }
  text = format_as_columns(::symbol_of(line), dot, line->argument.string(numeric_escapes), ::comment_of(line));
}

void pepp::tc::asmb_riscv::SourceVisitor::visit(const BlockDirective *line) {
  text = format_as_columns(::symbol_of(line), ".skip", line->argument.string(), ::comment_of(line));
}

void pepp::tc::asmb_riscv::SourceVisitor::visit(const EquateDirective *line) {
  text = format_as_columns(std::string{line->symbol.entry->name} + ":", ".equ", line->argument.string(),
                           ::comment_of(line));
}

void pepp::tc::asmb_riscv::SourceVisitor::visit(const SectionDirective *line) {
  const auto &flags = line->flags;
  const auto args = fmt::format("\"{}\", \"{}{}{}\", {}", line->name.value, flags.alloc ? "a" : "", flags.w ? "w" : "",
                                flags.x ? "x" : "", flags.z ? "@nobits" : "@progbits");
  text = format_as_columns("", ".section", args, ::comment_of(line));
}

void pepp::tc::asmb_riscv::SourceVisitor::visit(const OrgDirective *line) {
  const auto dot = line->behavior == OrgDirective::Behavior::BURN ? ".burn" : ".org";
  text = format_as_columns("", dot, line->argument.string(), ::comment_of(line));
}

void pepp::tc::asmb_riscv::SourceVisitor::visit(const ConditionalDirective *line) {
  std::string dot = "";
  using Behavior = ConditionalDirective::Behavior;
  switch (line->behavior) {
  case Behavior::IF: dot = ".if"; break;
  case Behavior::ELSEIF: dot = ".elseif"; break;
  case Behavior::ELSE: dot = ".else"; break;
  case Behavior::ENDIF: dot = ".endif"; break;
  }
  const auto arg = line->argument.string();
  text = format_as_columns("", dot, arg, ::comment_of(line));
}

void pepp::tc::asmb_riscv::SourceVisitor::visit(const InlineMacroDefinition *line) {
  const auto parameters = fmt::format("{}", fmt::join(line->parameters, ", "));
  text = fmt::format("{}\n{}\n{}",
                     format_as_columns("", ".macro " + std::string(line->name), parameters, ::comment_of(line)),
                     bits::rtrimmed_view(line->body), format_as_columns("", ".endm", "", ""));
}

void pepp::tc::asmb_riscv::SourceVisitor::visit(const FileDirective *line) {
  text = format_as_columns("", ".file", line->operands(numeric_escapes), ::comment_of(line));
}

void pepp::tc::asmb_riscv::SourceVisitor::visit(const LocDirective *line) {
  text = format_as_columns("", ".loc", line->operands(), ::comment_of(line));
}

void pepp::tc::asmb_riscv::SourceVisitor::visit(const SizeDirective *line) {
  text = format_as_columns("", ".size", line->operands(), ::comment_of(line));
}

void pepp::tc::asmb_riscv::SourceVisitor::visit(const SymbolDirective *line) {
  using enum SymbolDirective::Which;
  std::string directive, type;
  switch (line->which) {
  case Global: directive = ".globl"; break;
  case Hidden: directive = ".hidden"; break;
  case Local: directive = ".local"; break;
  case Weak: directive = ".weak"; break;
  case Function: directive = ".type", type = ", @function"; break;
  case Object: directive = ".type", type = ", @object"; break;
  case NoType: directive = ".type", type = ", @notype"; break;
  }
  text = format_as_columns("", directive, line->argument.string() + type, ::comment_of(line));
}

void pepp::tc::asmb_riscv::SourceVisitor::visit(const OptionDirective *line) {
  text = format_as_columns("", ".option", std::string(line->option), ::comment_of(line));
}

void pepp::tc::asmb_riscv::SourceVisitor::visit(const AttributeDirective *line) {
  text = format_as_columns("", ".attribute",
                           fmt::format("{}, {}", line->name, asmb::to_string(line->value, numeric_escapes)),
                           ::comment_of(line));
}

void pepp::tc::asmb_riscv::SourceVisitor::visit(const IdentDirective *line) {
  text = format_as_columns("", ".ident", asmb::to_string(line->text, numeric_escapes), ::comment_of(line));
}

void pepp::tc::asmb_riscv::SourceVisitor::visit(const CommonDirective *line) {
  text = format_as_columns("", ".comm", fmt::format("{}, {}, {}", line->symbol->name, line->size, line->alignment),
                           ::comment_of(line));
}

void pepp::tc::asmb_riscv::SourceVisitor::visit(const MacroInstantiation *line) {
  const auto args = fmt::format("{}", fmt::join(line->arguments, ", "));
  text = format_as_columns(::symbol_of(line), line->macro->name, args, ::comment_of(line));
}

std::string pepp::tc::asmb_riscv::format_source(const MachineIR *line) {
  SourceVisitor v;
  accept(v, line);
  return v.text;
}

std::vector<std::string> pepp::tc::asmb_riscv::format_source(std::span<MachineIR *const> program) {
  std::vector<std::string> ret;
  ret.reserve(program.size());
  for (const auto *line : asmb::formatted_lines(program)) ret.emplace_back(format_source(line));
  return ret;
}
