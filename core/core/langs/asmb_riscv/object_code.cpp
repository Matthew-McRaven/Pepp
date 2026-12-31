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

#include "core/langs/asmb_riscv/object_code.hpp"
#include <algorithm>
#include <array>
#include <fmt/format.h>
#include <map>
#include <memory>
#include <set>
#include <span>
#include <stdexcept>
#include <variant>
#include "core/arch/riscv/asmb/rvi_patterns.hpp"
#include "core/arch/riscv/isa/rv_base.hpp"
#include "core/arch/riscv/isa/rv_extensions.hpp"
#include "core/compile/ir_machine/attr_symbol.hpp"
#include "core/compile/ir_machine/line_function.hpp"
#include "core/compile/symbol/entry.hpp"
#include "core/compile/symbol/value.hpp"
#include "core/formats/elf/enums.hpp"
#include "core/formats/elf/riscv_attributes.hpp"
#include "core/langs/asmb/debug_info.hpp"
#include "core/langs/asmb/object_code.hpp"
#include "core/langs/asmb/object_code_error.hpp"
#include "core/langs/asmb_riscv/ir_lines.hpp"
#include "core/langs/asmb_riscv/text_format.hpp"
#include "core/macros.hpp"
#include "core/math/bitmanip/copy.hpp"
#include "ir_visitor.hpp"
#include "spdlog/spdlog.h"

namespace {
struct SpecialSection {
  std::string_view name;
  pepp::tc::SectionFlags::Flags flags;
};
// See "Special Sections" in the System V gABI.
constexpr auto special_sections = std::to_array<SpecialSection>({
    {".bss", {.r = true, .w = true, .z = true}},
    {".data", {.r = true, .w = true}},
    {".data1", {.r = true, .w = true}},
    {".fini", {.r = true, .x = true}},
    {".fini_array", {.r = true, .w = true}},
    {".init", {.r = true, .x = true}},
    {".init_array", {.r = true, .w = true}},
    {".preinit_array", {.r = true, .w = true}},
    {".rodata", {.r = true}},
    {".rodata1", {.r = true}},
    {".text", {.r = true, .x = true}},
});

// Returns the name without the suffix starting at a second dot (e.g., .data for .data.x).
std::string_view without_suffix(std::string_view name) { return name.substr(0, name.find('.', 1)); }
} // namespace

std::optional<pepp::tc::SectionFlags> pepp::tc::asmb_riscv::special_section_flags(std::string_view name) {
  const auto it = std::ranges::find(special_sections, without_suffix(name), &SpecialSection::name);
  return it == special_sections.end() ? std::nullopt : std::optional<SectionFlags>(it->flags);
}

bool pepp::tc::asmb_riscv::is_thread_local_section(std::string_view name) {
  const auto base = without_suffix(name);
  return base == ".tdata" || base == ".tbss";
}

std::vector<pepp::tc::MachineIR *> pepp::tc::asmb_riscv::allocate_commons(DiagnosticTable &diag, asmb::Context &ctx,
                                                                          std::span<MachineIR *const> prog) {
  using E = asmb::ObjectCodeError;
  using core::symbol::Binding;
  std::set<const core::symbol::Entry *> locals;
  std::vector<MachineIR *> allocated;
  const auto append = [&](MachineIR *line, const support::SourceLocation &location) {
    line->location = location;
    allocated.push_back(line);
  };
  for (const auto *line : prog) {
    if (const auto *directive = dynamic_cast<const SymbolDirective *>(line);
        directive && directive->which == SymbolDirective::Which::Local)
      locals.insert(asmb::lone_symbol(directive->argument.operand));
    const auto *common = dynamic_cast<const CommonDirective *>(line);
    if (!common) continue;
    auto &symbol = *common->symbol;
    if (locals.contains(&symbol)) {
      const Argument alignment{asmb::Immediate{common->alignment, 4}}, size{asmb::Immediate{common->size, 4}};
      append(ctx.make_line<AlignDirective>(AlignDirective::Which::ByteCount, alignment), line->location);
      auto *block = ctx.make_line<BlockDirective>(size);
      block->insert<SymbolDeclaration>(ctx.arena(), &symbol);
      append(block, line->location);
    } else if (!symbol.is_singly_defined())
      diag.add_message(line->location, E::to_string(E::UnaryError::Symbol_MultiplyDefined, symbol.name),
                       Severity::Fatal);
    else if (symbol.binding == Binding::Weak)
      diag.add_message(line->location, E::to_string(E::UnaryError::Symbol_WeakCommon, symbol.name), Severity::Fatal);
    else {
      symbol.binding = Binding::Global;
      symbol.value = std::make_shared<core::symbol::CommonValue>(common->size, common->alignment);
    }
  }
  std::vector<MachineIR *> ret(prog.begin(), prog.end());
  if (allocated.empty()) return ret;
  ret.push_back(ctx.make_line<SectionDirective>(Identifier(".bss"), *special_section_flags(".bss")));
  ret.insert(ret.end(), allocated.begin(), allocated.end());
  return ret;
}

namespace {
// Gives each alias the section of its target.
void assign_alias_sections(pepp::tc::DiagnosticTable &diag, std::span<pepp::tc::MachineIR *const> prog) {
  using E = pepp::tc::asmb::ObjectCodeError;
  for (const auto *line : prog) {
    if (line->type() != pepp::tc::EquateDirective::TYPE) continue;
    auto &entry = *line->typed_attribute<pepp::tc::SymbolDeclaration>()->entry;
    const auto &target = pepp::core::symbol::aliased_symbol(entry);
    if (target.is_undefined())
      diag.add_message(line->location, E::to_string(E::UnaryError::Equate_UndefinedSymbol, target.name),
                       pepp::tc::Severity::Fatal);
    // The linker places a common symbol, so an alias cannot share its section.
    else if (target.value->type() == pepp::core::symbol::Type::Common)
      diag.add_message(line->location, E::to_string(E::UnaryError::Equate_CommonSymbol, target.name),
                       pepp::tc::Severity::Fatal);
    entry.section_index = target.section_index;
  }
}
} // namespace

pepp::tc::asmb_riscv::SectionAnalysisResults
pepp::tc::asmb_riscv::split_to_sections(DiagnosticTable &diag, std::span<MachineIR *const> prog,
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
  // Opening a section takes pending lines as its prefix.
  const auto open_section = [&](const asmb::SectionDescriptor &desc) {
    grouped_ir.emplace_back(std::make_pair(desc, std::move(pending)));
    pending.clear();
    active = &grouped_ir.back();
  };

  for (auto *line : prog) {
    if (!active && contributes_nothing(line)) {
      pending.emplace_back(line);
      continue;
    } else if (line->type() != SectionDirective::TYPE && !active)
      open_section(initial_section); // Code-generating lines must belong to a section.

    // TODO: Check all symbol usages are not undefined
    // TODO: .ORG for this section.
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
          // As in GNU as, only warn for a special section.
          diag.add_message(line->location, message, special_section_flags(name) ? Severity::Warning : Severity::Fatal);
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
    // A .ORG's padding is never listed.
    case OrgDirective::TYPE: asmb::suppress_object_code(*line); break;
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
  suppress_zeroed_object_code(ret.grouped_ir);
  if (diag.count(Severity::Fatal) == 0) assign_alias_sections(diag, prog);
  return ret;
}

namespace {
using pepp::tc::asmb_riscv::IntegerInstruction;

// Returns the target of a conditional branch to a symbol which is not a constant, otherwise nullopt.
std::optional<pepp::tc::asmb::SymbolOffset> branch_target(const pepp::tc::MachineIR &line,
                                                          const pepp::core::symbol::LeafTable &symtab) {
  if (line.type() != IntegerInstruction::TYPE) return std::nullopt;
  const auto &branch = static_cast<const IntegerInstruction &>(line);
  if (branch.mnemonic.mn.type() != riscv::MnemonicDescriptor::Type::B) return std::nullopt;
  const auto target = pepp::tc::asmb::symbol_offset(branch.imm, symtab);
  return target && target->symbol->is_constant() ? std::nullopt : target;
}

// Mark as far each branch whose distance only the linker knows, since it may override a weak definition.
void mark_unresolved_branches(
    std::vector<std::pair<pepp::tc::asmb::SectionDescriptor, std::vector<pepp::tc::MachineIR *>>> &prog,
    const pepp::core::symbol::LeafTable &symtab) {
  for (auto &[desc, ir] : prog)
    for (auto *line : ir)
      if (const auto target = branch_target(*line, symtab); target)
        static_cast<IntegerInstruction &>(*line).far = target->symbol->is_undefined() ||
                                                       target->symbol->binding == pepp::core::symbol::Binding::Weak ||
                                                       target->symbol->section_index != desc.section_index;
}

// Mark as far each near branch whose offset does not fit the instruction. Returns true if it marks any.
bool mark_out_of_range_branches(
    std::vector<std::pair<pepp::tc::asmb::SectionDescriptor, std::vector<pepp::tc::MachineIR *>>> &prog,
    const pepp::tc::asmb::IRMemoryAddressTable<pepp::tc::asmb_riscv::Address> &addresses,
    const pepp::core::symbol::LeafTable &symtab) {
  bool marked = false;
  for (auto &[desc, ir] : prog)
    for (auto *line : ir) {
      const auto target = branch_target(*line, symtab);
      if (!target) continue;
      auto &branch = static_cast<IntegerInstruction &>(*line);
      const i64 symbol = target->symbol->value->value()();
      const i64 offset = symbol + target->addend - addresses.at(line).address;
      if (branch.far || branch.mnemonic.mn.imm_fits(static_cast<i32>(offset))) continue;
      branch.far = marked = true;
    }
  return marked;
}
} // namespace

pepp::tc::asmb::IRMemoryAddressTable<pepp::tc::asmb_riscv::Address>
pepp::tc::asmb_riscv::assign_addresses(DiagnosticTable &diag,
                                       std::vector<std::pair<asmb::SectionDescriptor, std::vector<MachineIR *>>> &prog,
                                       const pepp::core::symbol::LeafTable &symtab) {
  static const auto f = [](const pepp::tc::MachineIR *line) -> pepp::core::symbol::Type {
    auto isCode = dynamic_cast<const IntegerInstruction *>(&*line);
    return isCode ? pepp::core::symbol::Type::Code : pepp::core::symbol::Type::Object;
  };
  mark_unresolved_branches(prog, symtab);
  asmb::IRMemoryAddressTable<Address> ret;
  DiagnosticTable address_diag;
  // A far branch is longer, so marking one can push the target of another out of range.
  do {
    address_diag = {};
    ret = asmb::assign_addresses<Address>(address_diag, prog, f);
  } while (mark_out_of_range_branches(prog, ret, symtab));
  diag.merge(std::move(address_diag));
  return ret;
}

namespace pepp::tc::asmb_riscv {
struct ObjectVisitor : public IRVisitor {
  DiagnosticTable &diag;
  const asmb::IRMemoryAddressTable<Address> &ir_to_address;
  // Mapping of addresses->this section's IR
  const asmb::LinesByAddress &lines_by_address;
  const asmb::SectionDescriptor &section;
  // On each call, out_bytes will be shortened by the size of the visited line;
  bits::span<u8> out_bytes;
  std::vector<asmb::Relocation> &relocations;
  const pepp::core::symbol::LeafTable &symtab;
  ObjectVisitor(DiagnosticTable &, const asmb::IRMemoryAddressTable<Address> &, const asmb::LinesByAddress &,
                const asmb::SectionDescriptor &, bits::span<u8>, std::vector<asmb::Relocation> &,
                const pepp::core::symbol::LeafTable &);
  // Integer instructions can delegate to a shared implementation.
  void emit_line(const IntegerInstruction *line);
  // The value to encode for a line's operand at address, recording the relocation it needs (if any). nullopt if the
  // operand is invalid, which has been reported.
  std::optional<u32> operand_field(const MachineIR &line, const asmb::Operand &value,
                                   asmb::ArgumentConstraint constraint, u32 address);
  // Returns the fixup value written into the field at address, or nullopt if the operand is invalid. fixups must not
  // be empty, and the first one selects the field. As in gas, a PC-relative fixup to a target defined in this section
  // has the value S + A - P. Every other fixup has the value 0, which the linker overwrites.
  std::optional<u32> fixup_value(const MachineIR &line, std::span<const asmb::Relocation> fixups, u32 address);
  // Encode a far branch as the inverted branch over a jal to the target.
  // This buys you a 20-bit PC-relative offset at the cost of 4 extra bytes. That JAL can then target a thunk to perform
  // a full 32-bit jump.
  void emit_far_branch(const IntegerInstruction *line);
  // The value inside %pcrel_hi() at a given address. Nullopt if target is not an auipc or if it does not use
  // %pcrel_hi().
  std::optional<asmb::SymbolOffset> pcrel_hi_value(u32 address) const;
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

pepp::tc::asmb_riscv::ObjectVisitor::ObjectVisitor(DiagnosticTable &diag,
                                                   const asmb::IRMemoryAddressTable<Address> &ir_to_address,
                                                   const asmb::LinesByAddress &lines_by_address,
                                                   const asmb::SectionDescriptor &section, bits::span<u8> out_bytes,
                                                   std::vector<asmb::Relocation> &relocs,
                                                   const pepp::core::symbol::LeafTable &symtab)
    : diag(diag), ir_to_address(ir_to_address), lines_by_address(lines_by_address), section(section),
      out_bytes(out_bytes), relocations(relocs), symtab(symtab) {}

void pepp::tc::asmb_riscv::ObjectVisitor::visit(const EmptyLine *) {
  // Does not generate object code
}

void pepp::tc::asmb_riscv::ObjectVisitor::visit(const CommentLine *) {
  // Does not generate object code
}

void pepp::tc::asmb_riscv::ObjectVisitor::visit(const SymbolLine *) {
  // Does not generate object code
}

namespace {
using RV = pepp::bts::RelocationsRISCV;
using K = pepp::tc::expr::Kind;
using pepp::tc::asmb::constant_plus_symbol_pattern;
using pepp::tc::asmb::symbol_pattern;
constexpr std::array call_of_symbol{K::Symbolic, K::Call};
constexpr std::array call_of_constant_plus_symbol{K::Constant, K::Symbolic, K::Add, K::Call};
constexpr std::array symbol_minus_counter{K::Symbolic, K::LocationCounter, K::Subtract};
constexpr std::array constant_plus_symbol_minus_counter{K::Constant, K::Symbolic, K::Add, K::LocationCounter,
                                                        K::Subtract};
// The subtrahend is an Identifier, so that `symbol - .` matches only R_RISCV_32_PCREL.
constexpr std::array symbol_minus_symbol{K::Symbolic, K::Identifier, K::Subtract};
constexpr std::array constant_plus_symbol_minus_symbol{K::Constant, K::Symbolic, K::Add, K::Identifier, K::Subtract};

// The format of the IR an operand is encoded into. Fixup rules are keyed, and sorted, by format.
enum class IRFormat : u8 { B, J, U, I, S, Word, Half, Byte };

// A relocation of the form `[constant +] a - b` references two symbols and therefore generates two relocations.
// Generate a ADD (field + constant + a) and a SUB (field - B)
struct Difference {
  RV add;
  RV sub;
};
struct FixupRule {
  IRFormat format;
  pepp::tc::asmb::OperandPattern operand;
  std::variant<RV, Difference> fixup;
};

// Every (IR format, operand shape) which a relocation can express.
constexpr auto fixup_rules = std::to_array<FixupRule>({
    {IRFormat::B, symbol_pattern, RV::R_RISCV_BRANCH},
    {IRFormat::B, constant_plus_symbol_pattern, RV::R_RISCV_BRANCH},
    {IRFormat::J, symbol_pattern, RV::R_RISCV_JAL},
    {IRFormat::J, constant_plus_symbol_pattern, RV::R_RISCV_JAL},
    {IRFormat::U, {call_of_symbol, "%hi"}, RV::R_RISCV_HI20},
    {IRFormat::U, {call_of_constant_plus_symbol, "%hi"}, RV::R_RISCV_HI20},
    {IRFormat::U, {call_of_symbol, "%pcrel_hi"}, RV::R_RISCV_PCREL_HI20},
    {IRFormat::U, {call_of_constant_plus_symbol, "%pcrel_hi"}, RV::R_RISCV_PCREL_HI20},
    // Also relocates the jalr after the auipc.
    {IRFormat::U, {call_of_symbol, "%call_plt"}, RV::R_RISCV_CALL_PLT},
    {IRFormat::U, {call_of_constant_plus_symbol, "%call_plt"}, RV::R_RISCV_CALL_PLT},
    {IRFormat::I, {call_of_symbol, "%lo"}, RV::R_RISCV_LO12_I},
    {IRFormat::I, {call_of_constant_plus_symbol, "%lo"}, RV::R_RISCV_LO12_I},
    {IRFormat::I, {call_of_symbol, "%pcrel_lo"}, RV::R_RISCV_PCREL_LO12_I},
    {IRFormat::I, {call_of_constant_plus_symbol, "%pcrel_lo"}, RV::R_RISCV_PCREL_LO12_I},
    {IRFormat::S, {call_of_symbol, "%lo"}, RV::R_RISCV_LO12_S},
    {IRFormat::S, {call_of_constant_plus_symbol, "%lo"}, RV::R_RISCV_LO12_S},
    {IRFormat::S, {call_of_symbol, "%pcrel_lo"}, RV::R_RISCV_PCREL_LO12_S},
    {IRFormat::S, {call_of_constant_plus_symbol, "%pcrel_lo"}, RV::R_RISCV_PCREL_LO12_S},
    // Only a word may hold an address, while any data may hold a difference.
    {IRFormat::Word, symbol_pattern, RV::R_RISCV_32},
    {IRFormat::Word, constant_plus_symbol_pattern, RV::R_RISCV_32},
    {IRFormat::Word, {symbol_minus_counter}, RV::R_RISCV_32_PCREL},
    {IRFormat::Word, {constant_plus_symbol_minus_counter}, RV::R_RISCV_32_PCREL},
    {IRFormat::Word, {symbol_minus_symbol}, Difference{RV::R_RISCV_ADD32, RV::R_RISCV_SUB32}},
    {IRFormat::Word, {constant_plus_symbol_minus_symbol}, Difference{RV::R_RISCV_ADD32, RV::R_RISCV_SUB32}},
    {IRFormat::Half, {symbol_minus_symbol}, Difference{RV::R_RISCV_ADD16, RV::R_RISCV_SUB16}},
    {IRFormat::Half, {constant_plus_symbol_minus_symbol}, Difference{RV::R_RISCV_ADD16, RV::R_RISCV_SUB16}},
    {IRFormat::Byte, {symbol_minus_symbol}, Difference{RV::R_RISCV_ADD8, RV::R_RISCV_SUB8}},
    {IRFormat::Byte, {constant_plus_symbol_minus_symbol}, Difference{RV::R_RISCV_ADD8, RV::R_RISCV_SUB8}},
});
static_assert(std::ranges::is_sorted(fixup_rules, {}, &FixupRule::format), "Rules must be pre-sorted");

std::optional<IRFormat> format_of(const pepp::tc::MachineIR &line) {
  using Type = riscv::MnemonicDescriptor::Type;
  using Which = pepp::tc::LiteralDirective::Which;
  if (const auto *instruction = dynamic_cast<const IntegerInstruction *>(&line)) {
    switch (instruction->mnemonic.mn.type()) {
    case Type::B: return IRFormat::B;
    case Type::J: return IRFormat::J;
    case Type::U: return IRFormat::U;
    case Type::I: return IRFormat::I;
    case Type::S: return IRFormat::S;
    default: return std::nullopt;
    }
  } else if (const auto *literal = dynamic_cast<const pepp::tc::LiteralDirective *>(&line)) {
    switch (literal->which) {
    case Which::Byte1: return IRFormat::Byte;
    case Which::Byte2: return IRFormat::Half;
    case Which::Byte4: return IRFormat::Word;
    default: return std::nullopt;
    }
  }
  return std::nullopt;
}

struct AppendFixup {
  const pepp::tc::asmb::SimplifiedOperand &operand;
  u32 offset;
  std::vector<pepp::tc::asmb::Relocation> &out;

  void operator()(RV type) const { pepp::tc::asmb::append_relocations(type, operand, offset, out); }
  void operator()(const Difference &difference) const {
    // Append ADD before SUB, because fixup_value selects a field's value by the first type appended.
    pepp::tc::asmb::append_relocations(difference.add, operand, offset, out);
    const auto sub = bits::to_underlying(difference.sub);
    out.push_back(pepp::tc::asmb::Relocation{.target = {operand.symbols[1], 0}, .section_offset = offset, .type = sub});
  }
};

// If operand violates constraint then nullopt else value.
std::optional<u32> checked_value(pepp::tc::DiagnosticTable &diag, const pepp::tc::MachineIR &line,
                                 const pepp::tc::asmb::Operand &value, const pepp::core::symbol::LeafTable &symtab,
                                 pepp::tc::asmb::ArgumentConstraint constraint) {
  if (!pepp::tc::asmb::validate_argument(diag, line, value, symtab, constraint, 32)) return std::nullopt;
  return pepp::tc::asmb::value_as<u32>(value, symtab);
}
} // namespace

std::optional<u32> pepp::tc::asmb_riscv::ObjectVisitor::operand_field(const MachineIR &line, const asmb::Operand &value,
                                                                      asmb::ArgumentConstraint constraint,
                                                                      u32 address) {
  const auto format = format_of(line);
  const auto operand = format ? simplify_operand(value, symtab) : std::nullopt;
  if (const auto *rule = operand ? find_fixup_rule<FixupRule>(fixup_rules, *format, *operand) : nullptr) {
    // A constant symbol cannot be moved.
    if (operand->symbols[0]->is_constant()) return checked_value(diag, line, value, symtab, constraint);
    const auto first = relocations.size();
    std::visit(AppendFixup{*operand, address, relocations}, rule->fixup);
    return fixup_value(line, std::span(relocations).subspan(first), address);
  }
  // A `symbol [+ constant]` is left to validate_argument
  if (!symbol_offset(value, symtab) && value_needs_relocation(value, symtab)) {
    const auto message = asmb::ObjectCodeError::to_string(asmb::ObjectCodeError::NullaryError::Argument_NotRelocatable);
    diag.add_message(line.location, message, Severity::Error);
    return std::nullopt;
  } else return checked_value(diag, line, value, symtab, constraint);
}

std::optional<u32> pepp::tc::asmb_riscv::ObjectVisitor::fixup_value(const MachineIR &line,
                                                                    std::span<const asmb::Relocation> fixups,
                                                                    u32 address) {
  using enum RV;
  const auto type = static_cast<RV>(fixups.front().type);
  const auto &target = fixups.front().target;
  const auto known = [&](const asmb::SymbolOffset &symbol) {
    return !symbol.symbol->is_undefined() && symbol.symbol->section_index == section.section_index;
  };
  const auto distance = [&](const asmb::SymbolOffset &symbol, u32 from) {
    return static_cast<u32>(symbol.symbol->value->value()() + symbol.addend - from);
  };
  switch (type) {
  // The symbol must address the auipc holding the %pcrel_hi, since the linker adds the constant to its value.
  case R_RISCV_PCREL_LO12_I: [[fallthrough]];
  case R_RISCV_PCREL_LO12_S: {
    const auto auipc = target.symbol->is_undefined() ? 0 : target.symbol->value->value()();
    const auto hi = target.symbol->is_undefined() ? std::nullopt : pcrel_hi_value(auipc);
    if (!hi) {
      const auto message =
          asmb::ObjectCodeError::to_string(asmb::ObjectCodeError::NullaryError::Argument_UnpairedPcrelLo);
      diag.add_message(line.location, message, Severity::Error);
      return std::nullopt;
    }
    return known(*hi) ? (distance(*hi, auipc) + target.addend) & 0xFFF : 0;
  }
  case R_RISCV_CALL_PLT: [[fallthrough]];
  case R_RISCV_PCREL_HI20: return known(target) ? riscv::hi20(distance(target, address)) : 0;
  case R_RISCV_BRANCH: [[fallthrough]];
  case R_RISCV_JAL: [[fallthrough]];
  case R_RISCV_32_PCREL: return known(target) ? distance(target, address) : 0;
  default: return 0;
  }
}

std::optional<pepp::tc::asmb::SymbolOffset> pepp::tc::asmb_riscv::ObjectVisitor::pcrel_hi_value(u32 address) const {
  if (const auto found = lines_by_address.find(address); found == lines_by_address.end()) return std::nullopt;
  else if (const auto *instr = dynamic_cast<const IntegerInstruction *>(found->second);
           !instr || instr->mnemonic.mn.type() != riscv::MnemonicDescriptor::Type::U)
    return std::nullopt;
  else if (const auto operand = simplify_operand(instr->imm, symtab); !operand) return std::nullopt;
  else if (const auto *rule = find_fixup_rule<FixupRule>(fixup_rules, IRFormat::U, *operand); !rule)
    return std::nullopt;
  else if (const auto *type = std::get_if<RV>(&rule->fixup); !type || *type != RV::R_RISCV_PCREL_HI20)
    return std::nullopt;
  else return operand->target();
}

void pepp::tc::asmb_riscv::ObjectVisitor::emit_line(const IntegerInstruction *line) {
  // Delegate to Mnemonic, which will merge pre-filled fields with provided values.
  u32 imm = value_as<u32>(line->imm, symtab);
  // An argument which cannot be encoded is reported, and encoded as 0.
  if (const auto constraint = argument_constraint(*line); !is_empty(line->imm) && constraint)
    imm = operand_field(*line, line->imm, *constraint, ir_to_address.at(line).address).value_or(0);
  riscv::Values vals{.rs1 = line->rs1, .rs2 = line->rs2, .rd = line->rd, .imm = imm};
  auto encoded = line->mnemonic.mn.encode(vals).bits();
  bits::span<const u8> span{(const u8 *)&encoded, 4};
  bits::memcpy_endian(out_bytes.first(4), bits::Order::LittleEndian, span, bits::hostOrder());
  out_bytes = out_bytes.subspan(4);
}

void pepp::tc::asmb_riscv::ObjectVisitor::visit(const IntegerInstruction *line) {
  line->far ? emit_far_branch(line) : emit_line(line);
}

void pepp::tc::asmb_riscv::ObjectVisitor::emit_far_branch(const IntegerInstruction *line) {
  using enum RV;
  const u32 address = ir_to_address.at(line).address;
  // Flipping funct3's low bit inverts every branch condition (e.g., beq to bne).
  const u32 skip = line->mnemonic.mn.encode(riscv::Values{.rs1 = line->rs1, .rs2 = line->rs2, .imm = 8}).bits();
  const u32 inverted_branch = skip ^ (1u << 12);
  // assign_addresses only marks a branch to a symbol, so the jal always has a relocation.
  const auto target = symbol_offset(line->imm, symtab);
  if (!target) throw std::logic_error("Far branch has no symbolic target");
  const auto first = relocations.size();
  // Create a relocation for the JAL rather than the B.
  relocations.push_back(
      asmb::Relocation{.target = *target, .section_offset = address + 4, .type = bits::to_underlying(R_RISCV_JAL)});
  // The linker overwrites the jal's fixup value.
  const auto offset = fixup_value(*line, std::span(relocations).subspan(first), address + 4).value_or(0);
  const u32 jal = riscv::J.encode(riscv::Values{.imm = offset}).bits();
  bits::memcpy_endian(out_bytes.first(4), bits::Order::LittleEndian, inverted_branch);
  bits::memcpy_endian(out_bytes.subspan(4).first(4), bits::Order::LittleEndian, jal);
  out_bytes = out_bytes.subspan(8);
}

void pepp::tc::asmb_riscv::ObjectVisitor::visit(const AlignDirective *line) {
  const auto bytes = out_bytes.first(ir_to_address.at(line).size);
  std::ranges::fill(bytes, 0);
  // Execution can reach the padding of code, so end it with nops after zeros for any remainder.
  if (section.flags.x)
    for (auto nops = bytes.subspan(bytes.size() % 4); !nops.empty(); nops = nops.subspan(4))
      bits::memcpy_endian(nops.first(4), bits::Order::LittleEndian, riscv::NOP.encode(riscv::Values{}).bits());
  out_bytes = out_bytes.subspan(bytes.size());
}

void pepp::tc::asmb_riscv::ObjectVisitor::visit(const LiteralDirective *line) {
  auto addr_info = ir_to_address.at(line);
  const auto &value = line->argument.operand;
  const auto bytes = out_bytes.first(addr_info.size);
  // RV32 is little-endian.
  if (const auto constraint = argument_constraint(*line); !constraint)
    (void)serialize(value, symtab, bytes, bits::Order::LittleEndian);
  else
    bits::memcpy_endian(bytes, bits::Order::LittleEndian,
                        operand_field(*line, value, *constraint, addr_info.address).value_or(0));

  out_bytes = out_bytes.subspan(addr_info.size);
}

void pepp::tc::asmb_riscv::ObjectVisitor::visit(const BlockDirective *line) {
  auto addr_info = ir_to_address.at(line);
  std::ranges::fill(out_bytes.first(addr_info.size), 0);
  out_bytes = out_bytes.subspan(addr_info.size);
}

void pepp::tc::asmb_riscv::ObjectVisitor::visit(const EquateDirective *) {
  // Does not generate object code
}

void pepp::tc::asmb_riscv::ObjectVisitor::visit(const SectionDirective *) {
  // Does not generate object code
}

void pepp::tc::asmb_riscv::ObjectVisitor::visit(const OrgDirective *line) {
  // Suppress address if no object code is generated.
  const auto found = ir_to_address.find(line);
  if (found == ir_to_address.end()) return;
  const auto size = found->second.size;
  std::ranges::fill(out_bytes.first(size), 0);
  out_bytes = out_bytes.subspan(size);
}

void pepp::tc::asmb_riscv::ObjectVisitor::visit(const ConditionalDirective *) {
  // Does not generate object code
}

void pepp::tc::asmb_riscv::ObjectVisitor::visit(const FileDirective *) {
  // Does not generate object code
}

void pepp::tc::asmb_riscv::ObjectVisitor::visit(const LocDirective *) {
  // Does not generate object code
}

void pepp::tc::asmb_riscv::ObjectVisitor::visit(const SizeDirective *) {
  // Does not generate object code
}

void pepp::tc::asmb_riscv::ObjectVisitor::visit(const SymbolDirective *) {
  // Does not generate object code
}

void pepp::tc::asmb_riscv::ObjectVisitor::visit(const OptionDirective *) {
  // Does not generate object code
}

void pepp::tc::asmb_riscv::ObjectVisitor::visit(const AttributeDirective *) {
  // write_attributes() collects these lines.
}

void pepp::tc::asmb_riscv::ObjectVisitor::visit(const IdentDirective *) {
  // write_idents() collects these lines.
}

void pepp::tc::asmb_riscv::ObjectVisitor::visit(const CommonDirective *) {
  // allocate_commons() appends the lines holding the space of a local symbol.
}

void pepp::tc::asmb_riscv::ObjectVisitor::visit(const InlineMacroDefinition *) {
  // Does not generate object code
}

void pepp::tc::asmb_riscv::ObjectVisitor::visit(const MacroInstantiation *) {
  // Flattened before generating object code
}

} // namespace pepp::tc::asmb_riscv
std::optional<pepp::tc::asmb::ArgumentConstraint> pepp::tc::asmb_riscv::argument_constraint(const MachineIR &line) {
  using Which = LiteralDirective::Which;
  using Destination = riscv::Operand::Destination;
  using enum expr::Signedness;
  if (const auto *literal = dynamic_cast<const LiteralDirective *>(&line)) {
    switch (literal->which) {
    case Which::ASCII: return std::nullopt;
    case Which::Byte1: return asmb::ArgumentConstraint{8, Bits};
    case Which::Byte2: [[fallthrough]];
    case Which::Address2: return asmb::ArgumentConstraint{16, Bits};
    case Which::Byte4: return asmb::ArgumentConstraint{32, Bits};
    }
  } else if (const auto *instruction = dynamic_cast<const IntegerInstruction *>(&line)) {
    const auto &desc = instruction->mnemonic.mn;
    // Fence orderings are decoded by the parser rather than written as a value.
    if (desc.width_imm() == 0 || desc.sources(Destination::PRED) || desc.sources(Destination::SUCC))
      return std::nullopt;
    else if (desc.sources(Destination::SHAMT)) return asmb::ArgumentConstraint{5, Unsigned};
    // `lui rd, 0x65` writes the argument as given, while branch and jump targets drop their implicit low bit.
    else if (desc.type() == riscv::MnemonicDescriptor::Type::U)
      return asmb::ArgumentConstraint{desc.width_imm(), Unsigned};
    const u8 shift = desc.imm_shift();
    return asmb::ArgumentConstraint{static_cast<u8>(desc.width_imm() + shift), Signed, static_cast<u8>(1 << shift)};
  }
  return std::nullopt;
}

pepp::tc::asmb::ProgramObjectCodeResult
pepp::tc::asmb_riscv::to_object_code(DiagnosticTable &diag, const asmb::IRMemoryAddressTable<Address> &addresses,
                                     std::vector<std::pair<asmb::SectionDescriptor, std::vector<MachineIR *>>> &prog,
                                     const pepp::core::symbol::LeafTable &symtab) {
  return asmb::to_object_code<Address, ObjectVisitor>(diag, addresses, prog, symtab);
}

pepp::tc::asmb::ElfResult pepp::tc::asmb_riscv::to_elf(
    std::vector<std::pair<asmb::SectionDescriptor, std::vector<MachineIR *>>> &prog,
    const asmb::IRMemoryAddressTable<Address> &addrs, const asmb::ProgramObjectCodeResult &object_code,
    const pepp::core::symbol::LeafTable &symbols, const asmb::DebugLineFiles &files,
    const std::vector<const InlineMacroDefinition *> &macros, bits::span<const asmb::Listing> listings) {
  using namespace pepp::bts;
  SPDLOG_INFO("Creating RISC-V ELF");
  auto ret =
      asmb::sections_to_elf(ElfBits::b32, ElfEndian::le, ElfMachineType::EM_RISCV, prog, object_code, symbols, files);

  // RV32 addresses are 4 bytes.
  const auto r_riscv_32 = bits::to_underlying(RelocationsRISCV::R_RISCV_32);
  ret.source_lines = write_debug_info(ret.elf, 4, r_riscv_32, r_riscv_32, prog, addrs, symbols, listings, files,
                                      macros);
  return ret;
}

void pepp::tc::asmb_riscv::write_attributes(asmb::ElfResult &result, std::span<MachineIR *const> prog,
                                            riscv::Extensions extensions) {
  using bts::RISCVAttributeTag;
  std::map<u64, bts::RISCVAttributeValue> attributes;
  for (const auto *line : prog) {
    const auto *directive = dynamic_cast<const AttributeDirective *>(line);
    if (!directive) continue;
    else if (directive->tag == bits::to_underlying(RISCVAttributeTag::Arch))
      extensions = riscv::parse_isa_string(std::get<asmb::String>(directive->value).bytes).value();
    else if (const auto *text = std::get_if<asmb::String>(&directive->value))
      attributes.insert_or_assign(directive->tag, std::string(text->bytes));
    else attributes.insert_or_assign(directive->tag, std::get<asmb::Immediate>(directive->value).value);
  }
  attributes.emplace(bits::to_underlying(RISCVAttributeTag::Arch), riscv::normalized_isa_string(extensions));
  std::visit([&](auto &elf) { bts::add_riscv_attributes(*elf, attributes); }, result.elf);
}

void pepp::tc::asmb_riscv::copy_symbol_attributes(std::span<MachineIR *const> prog) {
  for (const auto *line : prog) {
    if (line->type() != EquateDirective::TYPE) continue;
    auto &entry = *line->typed_attribute<SymbolDeclaration>()->entry;
    // A label directly before another is an alias of it, so the end of a chain may lack a type or size.
    for (const auto *alias = as_alias(entry); alias; alias = as_alias(*alias->symbol_pointer)) {
      if (!entry.type) entry.type = alias->symbol_pointer->type;
      if (!entry.size) entry.size = alias->symbol_pointer->size;
    }
  }
}

void pepp::tc::asmb_riscv::write_idents(asmb::ElfResult &result, std::span<MachineIR *const> prog) {
  using namespace bts;
  std::vector<std::string_view> idents;
  for (const auto *line : prog)
    if (const auto *directive = dynamic_cast<const IdentDirective *>(line)) idents.push_back(directive->text.bytes);
  if (idents.empty()) return;
  const auto add_section = [&](auto &elf) {
    const auto index = add_named_section(*elf, ".comment", SectionTypes::SHT_PROGBITS);
    auto &header = elf->section_headers[index];
    header.sh_flags =
        bits::to_underlying(bts::SectionFlags::SHF_MERGE) | bits::to_underlying(bts::SectionFlags::SHF_STRINGS);
    header.sh_entsize = 1;
    header.sh_addralign = 1;
    auto &data = *elf->section_data[index];
    // Start .comment with an empty string, as GNU as does.
    data.append_cstr("");
    for (const auto ident : idents) data.append_cstr(ident);
  };
  std::visit(add_section, result.elf);
}
