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

#include "core/langs/asmb_pep/text_format.hpp"
#include <algorithm>
#include <fmt/format.h>
#include <functional>
#include <stdexcept>
#include <string>
#include "core/compile/ir_machine/attr_comment.hpp"
#include "core/compile/ir_machine/line_comment.hpp"
#include "core/compile/ir_machine/line_empty.hpp"
#include "core/compile/ir_machine/line_function.hpp"
#include "core/compile/ir_machine/line_macro.hpp"
#include "core/compile/ir_machine/line_symbol.hpp"
#include "core/compile/macro/macro_table.hpp"
#include "core/compile/symbol/entry.hpp"
#include "core/langs/asmb_pep/ir_lines.hpp"
#include "core/langs/asmb_pep/ir_visitor.hpp"
#include "core/langs/asmb_pep/object_code.hpp"
#include "core/math/bitmanip/strings.hpp"
#include "fmt/ranges.h"

std::string pepp::tc::asmb_pep::format_object_code(bits::span<const u8> bytes, u16 bytes_per_line, bool terminated) {
  const bits::SeparatorRule rules[] = {{.skipFirst = true, .separator = '\n', .modulus = bytes_per_line},
                                       {.skipFirst = false, .separator = ' ', .modulus = 1}};
  // Each byte takes two digits and a separator. bytes_to_ascii_hex writes a separator only while room remains.
  const size_t with_separators = 3 * bytes.size();
  // If terminated, need space for " zz" at the end. Otherwise, avoid writing a trailing separator.
  const size_t size = terminated ? with_separators + 2 : (bytes.empty() ? 0 : with_separators - 1);
  std::string ret(size, '\0');
  const auto end = bits::bytes_to_ascii_hex(bits::span<char>(ret.data(), ret.size()), bytes, rules);
  if (terminated) ret.replace(end, 2, "zz");
  return ret;
}

std::string pepp::tc::asmb_pep::format_as_columns(const std::string &col0, const std::string &col1,
                                                  const std::string &col2, const std::string &col3) {
  using O = FormatOptions;
  const auto formatted =
      fmt::format("{:<{}}{:<{}}{:<{}}{}", col0, O::col0_width, col1.size() >= O::col1_width ? col1 + " " : col1,
                  O::col1_width, col2, O::col2_width, col3);
  return bits::rtrimmed(formatted);
}

namespace {
// Returns the line's comment prefixed by ';', or an empty string if it has none.
std::string comment_of(const pepp::tc::MachineIR *line) {
  if (const auto *comment = line->typed_attribute<pepp::tc::Comment>(); comment)
    return fmt::format(";{}", comment->value);
  return "";
}
} // namespace

namespace pepp::tc::asmb_pep {
struct SourceVisitor : public IRVisitor {
  explicit SourceVisitor(const pep::Dialect &dialect) : dialect(dialect) {}
  const pep::Dialect &dialect;
  std::string text;
  void visit(const EmptyLine *);
  void visit(const CommentLine *);
  void visit(const SymbolLine *);
  void visit(const InstructionLine *);
  void visit(const AlignDirective *);
  void visit(const LiteralDirective *);
  void visit(const BlockDirective *);
  void visit(const EquateDirective *);
  void visit(const SectionDirective *);
  void visit(const AnnotateDirective *);
  void visit(const OrgDirective *);
  void visit(const ConditionalDirective *);
  void visit(const FileDirective *);
  void visit(const LocDirective *);
  void visit(const InlineMacroDefinition *);
  void visit(const MacroInstantiation *);
};
} // namespace pepp::tc::asmb_pep

void pepp::tc::asmb_pep::SourceVisitor::visit(const EmptyLine *) { text = ""; }

void pepp::tc::asmb_pep::SourceVisitor::visit(const CommentLine *line) {
  auto comment = fmt::format(";{}", line->comment.value);
  text = format_as_columns(comment, "", "", "");
}

void pepp::tc::asmb_pep::SourceVisitor::visit(const SymbolLine *line) {
  std::string comment = comment_of(line);
  text = format_as_columns(std::string{line->symbol.entry->name} + ":", "", "", comment);
}

void pepp::tc::asmb_pep::SourceVisitor::visit(const InstructionLine *line) {
  const auto &instruction = line->instruction;
  std::string symbol = "", comment = comment_of(line);
  if (auto maybe_symbol = line->typed_attribute<SymbolDeclaration>(); maybe_symbol)
    symbol = std::string{maybe_symbol->entry->name} + ":";
  std::vector<std::string> operands;
  if (!pep::is_unary(*instruction.row)) {
    operands.emplace_back(to_string(instruction.operand));
    if (instruction.mode != pep::default_addr(instruction.row->low_bits))
      operands.emplace_back(dialect.name(instruction.mode));
  }
  text = format_as_columns(symbol, std::string{instruction.row->mnemonic}, fmt::format("{}", fmt::join(operands, ",")),
                           comment);
}

void pepp::tc::asmb_pep::SourceVisitor::visit(const AlignDirective *line) {
  std::string symbol = "", comment = comment_of(line);
  if (auto maybe_symbol = line->typed_attribute<SymbolDeclaration>(); maybe_symbol)
    symbol = std::string{maybe_symbol->entry->name} + ":";
  text = format_as_columns(symbol, ".ALIGN", line->argument.string(), comment);
}

void pepp::tc::asmb_pep::SourceVisitor::visit(const LiteralDirective *line) {
  std::string symbol = "", dot = "", comment = comment_of(line);
  if (auto maybe_symbol = line->typed_attribute<SymbolDeclaration>(); maybe_symbol)
    symbol = std::string{maybe_symbol->entry->name} + ":";
  using Which = LiteralDirective::Which;
  switch (line->which) {
  case Which::ASCII: dot = ".ASCII"; break;
  case Which::Byte1: dot = ".BYTE"; break;
  case Which::Byte2: dot = ".WORD"; break;
  case Which::Address2: dot = ".ADDRSS"; break;
  default: throw std::logic_error("Invalid LiteralDirective kind");
  }

  text = format_as_columns(symbol, dot, line->argument.string(), comment);
}

void pepp::tc::asmb_pep::SourceVisitor::visit(const BlockDirective *line) {
  std::string symbol = "", comment = comment_of(line);
  if (auto maybe_symbol = line->typed_attribute<SymbolDeclaration>(); maybe_symbol)
    symbol = std::string{maybe_symbol->entry->name} + ":";
  text = format_as_columns(symbol, ".BLOCK", line->argument.string(), comment);
}

void pepp::tc::asmb_pep::SourceVisitor::visit(const EquateDirective *line) {
  std::string comment = comment_of(line);
  text = format_as_columns(std::string{line->symbol.entry->name} + ":", ".EQUATE", line->argument.string(), comment);
}

void pepp::tc::asmb_pep::SourceVisitor::visit(const SectionDirective *line) {
  std::array<std::string, 2> args;
  args[0] = fmt::format("\"{}\"", line->name.value);
  args[1] = fmt::format("\"{}\"", line->flags.to_string());
  std::string comment = comment_of(line);
  const auto joined_args = fmt::format("{}", fmt::join(args, ", "));
  text = format_as_columns("", ".SECTION", joined_args, comment);
}

void pepp::tc::asmb_pep::SourceVisitor::visit(const AnnotateDirective *line) {
  std::string dot = "", comment = comment_of(line);
  using Which = AnnotateDirective::Which;
  switch (line->which) {
  case Which::END: dot = ".END"; break;
  case Which::EXPORT: dot = ".EXPORT"; break;
  case Which::INPUT: dot = ".INPUT"; break;
  case Which::OUTPUT: dot = ".OUTPUT"; break;
  case Which::SCALL: dot = ".SCALL"; break;
  }

  text = format_as_columns("", dot, line->argument.string(), comment);
}

void pepp::tc::asmb_pep::SourceVisitor::visit(const OrgDirective *line) {
  std::string dot = "", comment = comment_of(line);
  using Behavior = OrgDirective::Behavior;
  switch (line->behavior) {
  case Behavior::BURN: dot = ".BURN"; break;
  case Behavior::ORG: dot = ".ORG"; break;
  }

  text = format_as_columns("", dot, line->argument.string(), comment);
}

void pepp::tc::asmb_pep::SourceVisitor::visit(const InlineMacroDefinition *line) {
  std::string symbol = "", comment = comment_of(line);

  const auto parameters = fmt::format("{}", fmt::join(line->parameters, ", "));

  // The body is printed without trailing whitespace, since we cannot format it.
  text = fmt::format("{}\n{}\n{}", format_as_columns("", ".MACRO " + std::string(line->name), parameters, comment),
                     bits::rtrimmed_view(line->body), format_as_columns("", ".ENDM", "", ""));
}

void pepp::tc::asmb_pep::SourceVisitor::visit(const ConditionalDirective *line) {
  std::string dot = "", comment = comment_of(line);
  using Behavior = ConditionalDirective::Behavior;
  switch (line->behavior) {
  case Behavior::IF: dot = ".IF"; break;
  case Behavior::ELSEIF: dot = ".ELSEIF"; break;
  case Behavior::ELSE: dot = ".ELSE"; break;
  case Behavior::ENDIF: dot = ".ENDIF"; break;
  }
  text = format_as_columns("", dot, line->argument.string(), comment);
}

void pepp::tc::asmb_pep::SourceVisitor::visit(const FileDirective *line) {
  text = format_as_columns("", ".FILE", fmt::format("{} {}", line->number, line->name.string()), ::comment_of(line));
}

void pepp::tc::asmb_pep::SourceVisitor::visit(const LocDirective *line) {
  text = format_as_columns("", ".LOC", line->operands(), ::comment_of(line));
}

void pepp::tc::asmb_pep::SourceVisitor::visit(const MacroInstantiation *line) {
  std::string symbol = "", comment = comment_of(line);
  if (auto maybe_symbol = line->typed_attribute<SymbolDeclaration>(); maybe_symbol)
    symbol = std::string{maybe_symbol->entry->name} + ":";
  const auto joined_args = fmt::format("{}", fmt::join(line->arguments, ", "));
  text = format_as_columns(symbol, line->macro->name, joined_args, comment);
}

std::string pepp::tc::asmb_pep::format_source(const pep::Dialect &dialect, const MachineIR *line) {
  SourceVisitor r(dialect);
  accept(r, line);
  return r.text;
}

std::vector<std::string> pepp::tc::asmb_pep::format_source(const pep::Dialect &dialect,
                                                           std::span<MachineIR *const> program) {
  std::vector<std::string> ret;
  ret.reserve(program.size());
  using namespace bits;
  for (const auto &line : program) {
    if (any(line->line_flags & MachineIR::Flags::HiddenFromSource)) continue;
    else if (line->type() == MachineFunction::TYPE) {
      const auto body = format_source(dialect, line->children());
      ret.insert(ret.end(), body.begin(), body.end());
    } else {
      SourceVisitor r(dialect);
      accept(r, line);
      ret.emplace_back(r.text);
    }
  }
  return ret;
}
