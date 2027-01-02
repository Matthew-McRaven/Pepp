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

#include "core/langs/asmb_pep/object_code.hpp"
#include <algorithm>
#include <stdexcept>
#include "core/compile/diagnostic/diagnostic_table.hpp"
#include "core/compile/ir_machine/line/directive.hpp"
#include "core/compile/symbol/entry.hpp"
#include "core/compile/symbol/symbol_table.hpp"
#include "core/formats/elf/enums.hpp"
#include "core/langs/asmb/debug_info.hpp"
#include "core/langs/asmb/elf_symbol.hpp"
#include "core/langs/asmb/object_code.hpp"
#include "core/langs/asmb/object_code_error.hpp"
#include "core/langs/asmb/relocatable_value.hpp"
#include "core/langs/asmb_pep/ir_lines.hpp"
#include "spdlog/spdlog.h"

namespace {
// In bytes.
constexpr u64 address_space = u64{1} << 16;

// Returns the line if it is an instruction with an operand specifier, otherwise nullptr.
const pepp::tc::asmb_pep::InstructionLine *with_operand_specifier(const pepp::tc::MachineIR &line) {
  if (line.type() != pepp::tc::asmb_pep::InstructionLine::TYPE) return nullptr;
  const auto &pep_line = static_cast<const pepp::tc::asmb_pep::InstructionLine &>(line);
  return pep::is_unary(*pep_line.instruction.row) ? nullptr : &pep_line;
}
} // namespace

namespace pepp::tc::asmb_pep {
namespace {
// Appends a directive's system call or port to the results. Reports a port whose symbol is a local label.
void append_scall_or_port(DiagnosticTable &diag, const AnnotateDirective &line, SectionAnalysisResults &results) {
  using enum AnnotateDirective::Which;
  if (line.which == END || line.which == EXPORT) return;
  const auto name = to_string(line.argument);
  const auto &symbol = *std::get<asmb::SymbolReference>(line.argument).target.symbol;
  if (line.which == SCALL) results.system_calls.emplace_back(name);
  // A port's ELF note needs a symbol, and .symtab omits local labels.
  else if (!symbol.is_undefined() && asmb::is_local_label(symbol)) {
    diag.add_message(line.location, to_string(asmb::ObjectCodeError::Port_LocalLabel, name), Severity::Error);
  } else if (line.which == INPUT) results.mmios.emplace_back(asmb::IO{.name = name, .type = asmb::IO::Type::kInput});
  else if (line.which == OUTPUT) results.mmios.emplace_back(asmb::IO{.name = name, .type = asmb::IO::Type::kOutput});
}

// Warns about a non-immediate ADDSP or SUBSP, since the debugger cannot follow it statically.
void check_sp_increment(DiagnosticTable &diag, const InstructionLine &line) {
  const auto behavior = line.instruction.row->behavior;
  if ((behavior == pep::SharedOpBehavior::ADDSP || behavior == pep::SharedOpBehavior::SUBSP) &&
      line.instruction.mode != pep::AddrMode::I)
    diag.add_message(line.location, to_string(asmb::ObjectCodeError::StackTrace_NotImmediate), Severity::Warning);
}

// Returns true for a .BURN directive, but not for a .ORG.
bool is_burn(const MachineIR &line) {
  return line.type() == OrgDirective::TYPE &&
         static_cast<const OrgDirective &>(line).which == OrgDirective::Which::BURN;
}

// Hides the object code of every line before the first .BURN.
void suppress_object_code_before_burn(std::span<MachineIR *const> prog) {
  const auto burn = std::ranges::find_if(prog, [](const MachineIR *line) { return is_burn(*line); });
  if (burn == prog.end()) return;
  for (auto it = prog.begin(); it != burn; ++it) asmb::suppress_object_code(**it);
}
} // namespace
} // namespace pepp::tc::asmb_pep

pepp::tc::asmb_pep::SectionAnalysisResults
pepp::tc::asmb_pep::split_to_sections(DiagnosticTable &diag, std::span<MachineIR *const> prog,
                                      asmb::SectionDescriptor initial_section) {
  SectionAnalysisResults ret{.sections = asmb::split_to_sections(diag, prog, initial_section)};

  int burn_count = 0;
  for (const auto *line : prog) {
    switch (line->type()) {
    case AnnotateDirective::TYPE: append_scall_or_port(diag, static_cast<const AnnotateDirective &>(*line), ret); break;
    case OrgDirective::TYPE:
      if (is_burn(*line) && burn_count++ > 0)
        diag.add_message(line->location, to_string(asmb::ObjectCodeError::Burn_Repeated), Severity::Fatal);
      break;
    case InstructionLine::TYPE:
      if (const auto *instr = with_operand_specifier(*line)) check_sp_increment(diag, *instr);
      break;
    default: break;
    }
  }
  suppress_object_code_before_burn(prog);
  return ret;
}

pepp::tc::asmb::AddressTable pepp::tc::asmb_pep::assign_addresses(DiagnosticTable &diag,
                                                                  std::vector<asmb::Section> &prog) {
  static constexpr auto is_code = [](const MachineIR &line) { return line.type() == InstructionLine::TYPE; };
  return asmb::assign_addresses(diag, prog, address_space, is_code);
}

namespace pepp::tc::asmb_pep {
namespace {
// Returns the relocation for an address in a field of the given width.
pepp::bts::RelocationsPep relocation_of_width(u8 width) {
  using enum pepp::bts::RelocationsPep;
  switch (width) {
  case 8: return R_PEP10_ABS8;
  case 16: return R_PEP10_ABS16;
  case 32: return R_PEP10_ABS32;
  default: throw std::logic_error("relocation_of_width: no relocation for the width");
  }
}

// The writer of one section's object code and relocations.
struct LineWriter {
  DiagnosticTable &diag;
  std::vector<asmb::Relocation> &relocations;
  const pepp::core::symbol::SymbolTable &symtab;

  void write_line(const MachineIR &line, u32 address, bits::span<u8> bytes);
  void write_instruction(const InstructionLine &line, u32 address, bits::span<u8> bytes);
  void write_literal(const LiteralDirective &line, u32 address, bits::span<u8> bytes);
  // Returns false after reporting an argument which cannot be encoded. Otherwise records its relocation, if any.
  bool check_and_relocate(const MachineIR &line, const asmb::Operand &arg, asmb::ArgumentConstraint constraint,
                          u32 offset);
};

void LineWriter::write_line(const MachineIR &line, u32 address, bits::span<u8> bytes) {
  switch (line.type()) {
  case InstructionLine::TYPE: write_instruction(static_cast<const InstructionLine &>(line), address, bytes); break;
  case LiteralDirective::TYPE: write_literal(static_cast<const LiteralDirective &>(line), address, bytes); break;
  // The storage starts as zeros.
  case AlignDirective::TYPE: [[fallthrough]];
  case BlockDirective::TYPE: [[fallthrough]];
  case OrgDirective::TYPE: break;
  default: throw std::logic_error("write_line: the line type has no object code");
  }
}

void LineWriter::write_instruction(const InstructionLine &line, u32 address, bits::span<u8> bytes) {
  const auto &instruction = line.instruction;
  bytes[0] = pep::encode(*instruction.row, instruction.mode);
  if (pep::is_unary(*instruction.row)) return;
  const u32 offset = address + 1; // Offset by 1 to reach operand specifier.
  const auto &operand = instruction.operand;
  if (check_and_relocate(line, operand, *argument_constraint(line), offset))
    (void)serialize(operand, symtab, bytes.subspan(1).first(2), bits::Order::BigEndian);
}

void LineWriter::write_literal(const LiteralDirective &line, u32 address, bits::span<u8> bytes) {
  const auto &operand = line.argument;
  // Only .ASCII lacks a constraint, and a string needs no relocation.
  const auto constraint = asmb::argument_constraint(line);
  if (!constraint || check_and_relocate(line, operand, *constraint, address))
    (void)serialize(operand, symtab, bytes, bits::Order::BigEndian);
}

bool LineWriter::check_and_relocate(const MachineIR &line, const asmb::Operand &arg,
                                    asmb::ArgumentConstraint constraint, u32 offset) {
  const auto value = asmb::evaluate_as_relocatable(arg, symtab);
  if (value && value->is_absolute()) return asmb::validate_value(diag, line, value->constant, constraint);
  else if (value && value->form() == asmb::OperandForm::Symbol && !value->function) {
    // R_PEP10_ABS8 truncates an address to a byte, so every Pep argument may hold an address.
    const auto type = relocation_of_width(constraint.bits);
    relocations.push_back({.target = value->target(), .section_offset = offset, .type = bits::to_underlying(type)});
    return true;
  }
  const auto not_symbol_offset = to_string(asmb::ObjectCodeError::Argument_NotSymbolOffset);
  const auto message =
      value ? not_symbol_offset : asmb::evaluation_error_message(arg, value.error(), not_symbol_offset);
  diag.add_message(line.location, message, Severity::Error);
  return false;
}
} // namespace

std::optional<asmb::ArgumentConstraint> argument_constraint(const MachineIR &line) {
  if (const auto *literal = dynamic_cast<const LiteralDirective *>(&line)) return asmb::argument_constraint(*literal);
  else if (with_operand_specifier(line)) return asmb::ArgumentConstraint{16, expr::Signedness::Bits};
  return std::nullopt;
}

asmb::ProgramObjectCodeResult to_object_code(DiagnosticTable &diag, const asmb::AddressTable &addresses,
                                             std::vector<asmb::Section> &prog,
                                             const pepp::core::symbol::SymbolTable &symtab) {
  const auto make_writer = [&](const asmb::Section &, std::vector<asmb::Relocation> &relocations) {
    return LineWriter{.diag = diag, .relocations = relocations, .symtab = symtab};
  };
  return asmb::to_object_code(diag, addresses, prog, address_space, make_writer);
}

} // namespace pepp::tc::asmb_pep

pepp::tc::asmb::ElfResult
pepp::tc::asmb_pep::to_elf(std::vector<asmb::Section> &prog, const asmb::AddressTable &addrs,
                           const asmb::ProgramObjectCodeResult &object_code,
                           const pepp::core::symbol::SymbolTable &symbols, const std::vector<asmb::IO> &mmios,
                           const asmb::DebugLineFiles &files, const std::vector<const InlineMacroDefinition *> &macros,
                           pepp::bts::ElfMachineType machine, bits::span<const asmb::Listing> listings) {
  using namespace pepp::bts;
  SPDLOG_INFO("Creating pep ELF");
  auto ret = asmb::sections_to_elf(ElfBits::b32, ElfEndian::be, machine, prog, object_code, symbols, files);

  // Pep/10 addresses are 2 bytes.
  const auto abs16 = bits::to_underlying(RelocationsPep::R_PEP10_ABS16);
  const auto abs32 = bits::to_underlying(RelocationsPep::R_PEP10_ABS32);
  ret.source_lines = write_debug_info(ret.elf, 2, abs16, abs32, prog, addrs, symbols, listings, files, macros);

  if (!mmios.empty()) {
    auto f = [&](auto &file) {
      if (!file) return;
      asmb::MMIONoteWriter writer(*file, find_named_section(*file, ".symtab"));
      for (const auto &io : mmios)
        if (!writer.add(io)) throw std::logic_error("to_elf: no symbol for MMIO port " + io.name);
    };
    std::visit(f, ret.elf);
  }
  return ret;
}
