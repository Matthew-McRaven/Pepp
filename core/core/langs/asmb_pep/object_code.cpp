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
#include <list>
#include <numeric>
#include <ranges>
#include "core/compile/diagnostic/diagnostic_table.hpp"
#include "core/compile/ir_machine/line_comment.hpp"
#include "core/compile/ir_machine/line_directive.hpp"
#include "core/compile/ir_machine/line_empty.hpp"
#include "core/compile/ir_machine/line_function.hpp"
#include "core/compile/ir_machine/line_macro.hpp"
#include "core/compile/symbol/entry.hpp"
#include "core/compile/symbol/leaf_table.hpp"
#include "core/compile/symbol/value.hpp"
#include "core/formats/elf/enums.hpp"
#include "core/langs/asmb/debug_info.hpp"
#include "core/langs/asmb/object_code.hpp"
#include "core/langs/asmb/object_code_error.hpp"
#include "core/langs/asmb_pep/ir_lines.hpp"
#include "core/langs/asmb_pep/ir_visitor.hpp"
#include "core/langs/asmb_pep/text_format.hpp"
#include "core/math/bitmanip/copy.hpp"
#include "fmt/format.h"
#include "spdlog/spdlog.h"
#include "zpp_bits.h"

namespace {
using PepRelocation = pepp::bts::RelocationsPep;
using pepp::tc::asmb::constant_plus_symbol_pattern;
using pepp::tc::asmb::symbol_pattern;

enum class IRFormat : u8 { OperandSpecifier, Byte, Word };

struct FixupRule {
  IRFormat format;
  pepp::tc::asmb::OperandPattern operand;
  PepRelocation fixup;
};

// Every (IR format, operand pattern) which needs to be relocated in Pep/10
constexpr auto fixup_rules = std::to_array<FixupRule>({
    {IRFormat::OperandSpecifier, symbol_pattern, PepRelocation::R_PEP10_ABS16},
    {IRFormat::OperandSpecifier, constant_plus_symbol_pattern, PepRelocation::R_PEP10_ABS16},
    // R_PEP10_ABS8 truncates an address to a byte.
    {IRFormat::Byte, symbol_pattern, PepRelocation::R_PEP10_ABS8},
    {IRFormat::Byte, constant_plus_symbol_pattern, PepRelocation::R_PEP10_ABS8},
    {IRFormat::Word, symbol_pattern, PepRelocation::R_PEP10_ABS16},
    {IRFormat::Word, constant_plus_symbol_pattern, PepRelocation::R_PEP10_ABS16},
});
static_assert(std::ranges::is_sorted(fixup_rules, {}, &FixupRule::format), "Rules must be pre-sorted");

// Returns the line if it is an instruction with an operand specifier, otherwise nullptr.
const pepp::tc::asmb_pep::InstructionLine *with_operand_specifier(const pepp::tc::MachineIR &line) {
  if (line.type() != pepp::tc::asmb_pep::InstructionLine::TYPE) return nullptr;
  const auto &pep_line = static_cast<const pepp::tc::asmb_pep::InstructionLine &>(line);
  return pep::is_unary(*pep_line.instruction.row) ? nullptr : &pep_line;
}

std::optional<IRFormat> format_of(const pepp::tc::MachineIR &line) {
  using Which = pepp::tc::LiteralDirective::Which;
  if (with_operand_specifier(line)) return IRFormat::OperandSpecifier;
  else if (const auto *literal = dynamic_cast<const pepp::tc::LiteralDirective *>(&line)) {
    if (literal->which == Which::Byte1) return IRFormat::Byte;
    else if (literal->which == Which::Byte2 || literal->which == Which::Address2) return IRFormat::Word;
  }
  return std::nullopt;
}

// Returns the fixup rule for a line's operand, or nullptr if none matches.
const FixupRule *find_fixup(const pepp::tc::MachineIR &line,
                            const std::optional<pepp::tc::asmb::SimplifiedOperand> &operand) {
  const auto format = format_of(line);
  return format && operand ? pepp::tc::asmb::find_fixup_rule<FixupRule>(fixup_rules, *format, *operand) : nullptr;
}
} // namespace

pepp::tc::asmb_pep::SectionAnalysisResults
pepp::tc::asmb_pep::split_to_sections(DiagnosticTable &diag, std::vector<MachineIR *> &prog,
                                      const pepp::core::symbol::LeafTable &symtab,
                                      asmb::SectionDescriptor initial_section) {
  SectionAnalysisResults ret;
  auto &grouped_ir = ret.grouped_ir;
  // Only create sections as-needed.
  decltype(&grouped_ir[0]) active = nullptr;
  // Blank / comment lines should not force a section to exist but should still be emitted in source order.
  std::vector<pepp::tc::MachineIR *> pending;
  const auto contributes_nothing = [](const auto &line) {
    return line->type() == static_cast<int>(MachineIR::Type::Empty) ||
           line->type() == static_cast<int>(MachineIR::Type::Comment) || line->type() == FileDirective::TYPE ||
           line->type() == LocDirective::TYPE;
  };
  // A symbol which can move must be used in a form which a fixup rule can relocate.
  const auto check_operand = [&diag, &symtab](const MachineIR &line, const asmb::Operand &arg) {
    if (value_needs_relocation(arg, symtab) && !find_fixup(line, simplify_operand(arg, symtab)))
      diag.add_message(line.location, "operands referencing symbols must be of the form symbol [+ constant]",
                       Severity::Error);
  };
  // Stack adjustments the debugger cannot follow statically.
  const auto check_sp_increment = [&diag](const InstructionLine &line) {
    const auto behavior = line.instruction.row->behavior;
    if ((behavior == pep::SharedOpBehavior::ADDSP || behavior == pep::SharedOpBehavior::SUBSP) &&
        line.instruction.mode != pep::AddrMode::I)
      diag.add_message(line.location, "stack trace not possible unless immediate addressing is specified",
                       Severity::Warning);
  };
  int burn_count = 0;
  // Opening a section takes pending lines as its prefix.
  const auto open_section = [&](const asmb::SectionDescriptor &desc) {
    grouped_ir.emplace_back(std::make_pair(desc, std::move(pending)));
    pending.clear();
    active = &grouped_ir.back();
  };

  for (auto &line : prog) {
    if (!active && contributes_nothing(line)) {
      pending.emplace_back(line);
      continue;
    } else if (line->type() != SectionDirective::TYPE && !active)
      open_section(initial_section); // Code-generating lines must belong to a section.

    // TODO: Check all symbol usages are not undefined
    using Type = MachineIR::Type;

    // Compile-time visitor pattern where the only virtual call should be type().
    switch (line->type()) {
    case SectionDirective::TYPE: {
      // If no existing section has the same name, create a new section with the provided flags.
      // When the section already exists, ensure that the flags match before switching to that section,
      auto *as_section = static_cast<pepp::tc::SectionDirective *>(line);
      auto flags = as_section->flags;
      auto name = std::string(as_section->name.value);
      auto existing_sec =
          std::find_if(grouped_ir.begin(), grouped_ir.end(), [&name](auto &i) { return i.first.name == name; });
      if (existing_sec == grouped_ir.end()) {
        asmb::SectionDescriptor desc{.name = name, .flags = flags};
        // Compute the index in the ELF file which this section will become.
        desc.section_index = desc.section_base_index + ret.grouped_ir.size();
        open_section(desc);
      } else {
        if (existing_sec->first.flags != flags) {
          const auto message =
              asmb::ObjectCodeError::to_string(asmb::ObjectCodeError::UnaryError::Section_FlagsChanged, name);
          diag.add_message(line->location, message, Severity::Fatal);
        }
        // Always continue processing the current section to maximimize the number of errors that can be reported in one
        // pass.
        active = &*existing_sec;
      }
      break;
    }
    case AlignDirective::TYPE: {
      auto *as_align = static_cast<pepp::tc::AlignDirective *>(line);
      active->first.alignment = std::max(active->first.alignment, static_cast<u32>(as_align->alignment()));
      break;
    }
    case AnnotateDirective::TYPE: {
      auto *as_annotate = static_cast<pepp::tc::asmb_pep::AnnotateDirective *>(line);
      if (as_annotate->which == AnnotateDirective::Which::END || as_annotate->which == AnnotateDirective::Which::EXPORT)
        break;
      auto arg_str = as_annotate->argument.string();
      const auto &symbol = *std::get<asmb::SymbolReference>(as_annotate->argument.operand).target.symbol;
      if (as_annotate->which == AnnotateDirective::Which::SCALL) ret.system_calls.emplace_back(arg_str);
      // A port's ELF note needs a symbol, and .symtab omits local labels.
      else if (!symbol.is_undefined() && asmb::is_local_label(symbol)) {
        const auto message =
            asmb::ObjectCodeError::to_string(asmb::ObjectCodeError::UnaryError::Port_LocalLabel, arg_str);
        diag.add_message(line->location, message, Severity::Error);
      } else if (as_annotate->which == AnnotateDirective::Which::INPUT)
        ret.mmios.emplace_back(asmb::IO{.name = arg_str, .type = asmb::IO::Type::kInput});
      else if (as_annotate->which == AnnotateDirective::Which::OUTPUT)
        ret.mmios.emplace_back(asmb::IO{.name = arg_str, .type = asmb::IO::Type::kOutput});
      break;
    }
    case OrgDirective::TYPE: {
      auto *as_org = static_cast<pepp::tc::OrgDirective *>(line);
      // A .ORG's padding is never listed.
      if (as_org->behavior == OrgDirective::Behavior::ORG) asmb::suppress_object_code(*line);
      else if (burn_count++ > 0) {
        diag.add_message(line->location, "only one .BURN is allowed", Severity::Fatal);
      }
      break;
    }
    case InstructionLine::TYPE: {
      if (const auto *instr = with_operand_specifier(*line)) {
        check_operand(*line, instr->instruction.operand);
        check_sp_increment(*instr);
      }
      break;
    }
    case LiteralDirective::TYPE: check_operand(*line, static_cast<LiteralDirective *>(line)->argument.operand); break;
    case InlineMacroDefinition::TYPE: [[fallthrough]];
    case MacroInstantiation::TYPE: throw std::logic_error("Cannot perform code generation on macros");
    case MachineFunction::TYPE: throw std::logic_error("Cannot perform code generation on function nodes");

    default: break;
    }

    if (auto symbol_attr = line->typed_attribute<SymbolDeclaration>(); symbol_attr) {
      if (!symbol_attr->entry->is_singly_defined()) {
        const auto symbol = std::string(symbol_attr->entry->name);
        const auto message =
            asmb::ObjectCodeError::to_string(asmb::ObjectCodeError::UnaryError::Symbol_MultiplyDefined, symbol);
        diag.add_message(line->location, message, Severity::Fatal);
      }
      // Symbols need to know their defining section to enable relocations.
      symbol_attr->entry->section_index = active->first.section_index;
    }
    if (auto counter = line->typed_attribute<LocationCounterDeclaration>(); counter)
      counter->entry->section_index = active->first.section_index;

    active->second.emplace_back(line);
  }

  // Whole file was comments, but still create a section to hold our pending lines for the sake of formatting.
  if (!pending.empty()) open_section(initial_section);
  suppress_zeroed_object_code(grouped_ir);
  asmb::suppress_object_code_before_burn(prog);
  return ret;
}

pepp::tc::asmb::IRMemoryAddressTable<pepp::tc::asmb_pep::Address>
pepp::tc::asmb_pep::assign_addresses(DiagnosticTable &diag,
                                     std::vector<std::pair<asmb::SectionDescriptor, std::vector<MachineIR *>>> &prog) {
  static const auto f = [](const pepp::tc::MachineIR *line) -> pepp::core::symbol::Type {
    return line->type() == InstructionLine::TYPE ? pepp::core::symbol::Type::Code : pepp::core::symbol::Type::Object;
  };
  return asmb::assign_addresses<Address>(diag, prog, f);
}

namespace pepp::tc::asmb_pep {
struct ObjectVisitor : public IRVisitor {
  DiagnosticTable &diag;
  const asmb::IRMemoryAddressTable<Address> &ir_to_address;
  // On each call, out_bytes will be shortened by the size of the visited line;
  bits::span<u8> out_bytes;
  std::vector<asmb::Relocation> &relocations;
  const pepp::core::symbol::LeafTable &symtab;
  // Lines by address and the section are unused, since every Pep relocation is absolute.
  ObjectVisitor(DiagnosticTable &, const asmb::IRMemoryAddressTable<Address> &, const asmb::LinesByAddress &,
                const asmb::SectionDescriptor &, bits::span<u8>, std::vector<asmb::Relocation> &,
                const pepp::core::symbol::LeafTable &);
  // Record a relocation for the argument at offset into the section. False if it can't be relocated.
  bool relocate(const MachineIR &line, const asmb::Operand &arg, u16 offset);
  void visit(const EmptyLine *) override;
  void visit(const CommentLine *) override;
  void visit(const SymbolLine *) override;
  void visit(const InstructionLine *) override;
  void visit(const AlignDirective *) override;
  void visit(const LiteralDirective *) override;
  void visit(const BlockDirective *) override;
  void visit(const EquateDirective *) override;
  void visit(const SectionDirective *) override;
  void visit(const AnnotateDirective *) override;
  void visit(const OrgDirective *) override;
  void visit(const ConditionalDirective *) override;
  void visit(const FileDirective *) override;
  void visit(const LocDirective *) override;
  void visit(const SizeDirective *) override;
  void visit(const InlineMacroDefinition *) override;
  void visit(const MacroInstantiation *) override;
};

pepp::tc::asmb_pep::ObjectVisitor::ObjectVisitor(DiagnosticTable &diag,
                                                 const asmb::IRMemoryAddressTable<Address> &ir_to_address,
                                                 const asmb::LinesByAddress &, const asmb::SectionDescriptor &,
                                                 bits::span<u8> out_bytes, std::vector<asmb::Relocation> &relocs,
                                                 const pepp::core::symbol::LeafTable &symtab)
    : diag(diag), ir_to_address(ir_to_address), out_bytes(out_bytes), relocations(relocs), symtab(symtab) {}

namespace {
// The linker fills in undefined symbols, and addresses of code/data may shift. Constants cannot move.
bool needs_relocation(const pepp::core::symbol::Entry &symbol) {
  using enum pepp::core::symbol::Type;
  const auto &value = symbol.value;
  return symbol.is_undefined() || value == nullptr || value->type() == Object || value->type() == Code ||
         value->type() == LocationCounter;
}
} // namespace

bool pepp::tc::asmb_pep::ObjectVisitor::relocate(const MachineIR &line, const asmb::Operand &arg, u16 offset) {
  const auto simplified = simplify_operand(arg, symtab);
  const auto *rule = find_fixup(line, simplified);
  // This should be a previously-reported error, but allow the object code to be generated without crashing.
  if (!rule) return !value_needs_relocation(arg, symtab);
  else if (needs_relocation(*simplified->symbols[0])) append_relocations(rule->fixup, *simplified, offset, relocations);
  return true;
}

void pepp::tc::asmb_pep::ObjectVisitor::visit(const EmptyLine *) {
  // Does not generate object code
}

void pepp::tc::asmb_pep::ObjectVisitor::visit(const CommentLine *) {
  // Does not generate object code
}

void pepp::tc::asmb_pep::ObjectVisitor::visit(const SymbolLine *) {
  // Does not generate object code
}

void pepp::tc::asmb_pep::ObjectVisitor::visit(const InstructionLine *line) {
  const auto &instruction = line->instruction;
  const auto addr_info = ir_to_address.at(line);
  out_bytes[0] = pep::encode(*instruction.row, instruction.mode);
  if (!pep::is_unary(*instruction.row)) {
    const u16 offset = addr_info.address + 1; // Offset by 1 to reach operand specifier.
    const auto &operand = instruction.operand;
    if (validate_argument(diag, *line, operand, symtab, *argument_constraint(*line), 16, true) &&
        relocate(*line, operand, offset))
      (void)serialize(operand, symtab, out_bytes.subspan(1).first(2), bits::Order::BigEndian);
    else std::ranges::fill(out_bytes.subspan(1).first(2), 0);
  }
  out_bytes = out_bytes.subspan(addr_info.size);
}

void pepp::tc::asmb_pep::ObjectVisitor::visit(const AlignDirective *line) {
  auto addr_info = ir_to_address.at(line);
  std::ranges::fill(out_bytes.first(addr_info.size), 0);
  out_bytes = out_bytes.subspan(addr_info.size);
}

void pepp::tc::asmb_pep::ObjectVisitor::visit(const LiteralDirective *line) {
  auto addr_info = ir_to_address.at(line);
  const auto &operand = line->argument.operand;
  // R_PEP10_ABS8 truncates an address to a byte, so every Pep argument may hold an address.
  const auto constraint = argument_constraint(*line);
  if ((!constraint || validate_argument(diag, *line, operand, symtab, *constraint, 16, true)) &&
      relocate(*line, operand, addr_info.address))
    (void)serialize(operand, symtab, out_bytes.first(addr_info.size), bits::Order::BigEndian);
  else std::ranges::fill(out_bytes.first(addr_info.size), 0);

  out_bytes = out_bytes.subspan(addr_info.size);
}

void pepp::tc::asmb_pep::ObjectVisitor::visit(const BlockDirective *line) {
  auto addr_info = ir_to_address.at(line);
  std::ranges::fill(out_bytes.first(addr_info.size), 0);
  out_bytes = out_bytes.subspan(addr_info.size);
}

void pepp::tc::asmb_pep::ObjectVisitor::visit(const EquateDirective *) {
  // Does not generate object code
}

void pepp::tc::asmb_pep::ObjectVisitor::visit(const SectionDirective *) {
  // Does not generate object code
}

void pepp::tc::asmb_pep::ObjectVisitor::visit(const AnnotateDirective *) {
  // Does not generate object code
}

void pepp::tc::asmb_pep::ObjectVisitor::visit(const OrgDirective *line) {
  // Suppress address if no object code is generated.
  const auto found = ir_to_address.find(line);
  if (found == ir_to_address.end()) return;
  const auto size = found->second.size;
  std::ranges::fill(out_bytes.first(size), 0);
  out_bytes = out_bytes.subspan(size);
}

void pepp::tc::asmb_pep::ObjectVisitor::visit(const ConditionalDirective *) {
  // Does not generate object code
}

void pepp::tc::asmb_pep::ObjectVisitor::visit(const FileDirective *) {
  // Does not generate object code
}

void pepp::tc::asmb_pep::ObjectVisitor::visit(const LocDirective *) {
  // Does not generate object code
}

void pepp::tc::asmb_pep::ObjectVisitor::visit(const SizeDirective *) {
  // Does not generate object code
}

void pepp::tc::asmb_pep::ObjectVisitor::visit(const InlineMacroDefinition *) {
  // Does not generate object code
}

void pepp::tc::asmb_pep::ObjectVisitor::visit(const MacroInstantiation *) {
  // Does not generate object code
}

std::optional<asmb::ArgumentConstraint> argument_constraint(const MachineIR &line) {
  using Which = LiteralDirective::Which;
  using enum expr::Signedness;
  if (const auto *literal = dynamic_cast<const LiteralDirective *>(&line)) {
    switch (literal->which) {
    case Which::ASCII: return std::nullopt;
    case Which::Byte1: return asmb::ArgumentConstraint{8, Bits};
    case Which::Byte2: [[fallthrough]];
    case Which::Address2: return asmb::ArgumentConstraint{16, Bits};
    case Which::Byte4: return asmb::ArgumentConstraint{32, Bits};
    }
  } else if (with_operand_specifier(line)) return asmb::ArgumentConstraint{16, Bits};
  return std::nullopt;
}

asmb::ProgramObjectCodeResult
to_object_code(DiagnosticTable &diag, const asmb::IRMemoryAddressTable<Address> &addresses,
               std::vector<std::pair<asmb::SectionDescriptor, std::vector<MachineIR *>>> &prog,
               const pepp::core::symbol::LeafTable &symtab) {
  // Every section shares the 16-bit address space, so their sizes are summed, NOBITS included.
  u64 total = 0;
  for (const auto &[desc, ir] : prog) total += desc.byte_count;
  if (total > address_space_size) {
    // No one line is at fault, so the error covers the whole file.
    using support::Location;
    diag.add_message(support::LocationInterval(Location(0, 0), Location(Location::MAX, Location::MAX)),
                     fmt::format("object code must fit within {} bytes.", address_space_size), Severity::Fatal);
    return {};
  }
  return asmb::to_object_code<Address, ObjectVisitor>(diag, addresses, prog, symtab);
}

} // namespace pepp::tc::asmb_pep

pepp::tc::asmb::ElfResult
pepp::tc::asmb_pep::to_elf(std::vector<std::pair<asmb::SectionDescriptor, std::vector<MachineIR *>>> &prog,
                           const asmb::IRMemoryAddressTable<Address> &addrs,
                           const asmb::ProgramObjectCodeResult &object_code,
                           const pepp::core::symbol::LeafTable &symbols, const std::vector<asmb::IO> &mmios,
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
