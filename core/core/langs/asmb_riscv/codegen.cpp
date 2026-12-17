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

#include "core/langs/asmb_riscv/codegen.hpp"
#include <algorithm>
#include <array>
#include <fmt/format.h>
#include <span>
#include <stdexcept>
#include <variant>
#include "core/arch/riscv/asmb/rvi_patterns.hpp"
#include "core/compile/ir_linear/attr_symbol.hpp"
#include "core/compile/ir_value/expression.hpp"
#include "core/compile/ir_value/numeric.hpp"
#include "core/compile/ir_value/symbolic.hpp"
#include "core/formats/elf/enums.hpp"
#include "core/langs/asmb/codegen.hpp"
#include "core/langs/asmb/codegen_error.hpp"
#include "core/langs/asmb/debug_info.hpp"
#include "core/langs/asmb_riscv/ir_lines.hpp"
#include "core/langs/asmb_riscv/text_format.hpp"
#include "core/macros.hpp"
#include "core/math/bitmanip/copy.hpp"
#include "ir_visitor.hpp"
#include "spdlog/spdlog.h"

pepp::tc::RISCVSectionAnalysisResults pepp::tc::riscv_split_to_sections(DiagnosticTable &diag, IRProgram &prog,
                                                                        SectionDescriptor initial_section) {
  RISCVSectionAnalysisResults ret;
  auto &grouped_ir = ret.grouped_ir;
  // Only create sections as-needed.
  decltype(&grouped_ir[0]) active = nullptr;
  // Blank / comment lines should not force a section to exist but should still be emitted in source order.
  pepp::tc::IRProgram pending;
  const auto contributes_nothing = [](const auto &line) {
    return line->type() == static_cast<int>(LinearIRType::Empty) ||
           line->type() == static_cast<int>(LinearIRType::Comment);
  };
  // Opening a section takes pending lines as its prefix.
  const auto open_section = [&](const SectionDescriptor &desc) {
    grouped_ir.emplace_back(std::make_pair(desc, std::move(pending)));
    pending.clear();
    active = &grouped_ir.back();
  };

  for (auto &line : prog) {
    if (!active && contributes_nothing(line)) {
      pending.emplace_back(line);
      continue;
    } else if (line->type() != DotSection::TYPE && !active)
      open_section(initial_section); // Code-generating lines must belong to a section.

    // TODO: Check all symbol usages are not undefined
    // TODO: .ORG for this section.
    using Type = LinearIRType;

    // Compile-time visitor pattern where the only virtual call should be type().
    switch (line->type()) {
    case DotSection::TYPE: {
      // If no existing section has the same name, create a new section with the provided flags.
      // When the section already exists, ensure that the flags match before switching to that section,
      auto as_section = std::static_pointer_cast<pepp::tc::DotSection>(line);
      auto flags = as_section->flags;
      auto name = std::string(as_section->name.value);
      auto existing_sec =
          std::find_if(grouped_ir.begin(), grouped_ir.end(), [&name](auto &i) { return i.first.name == name; });
      if (existing_sec == grouped_ir.end()) {
        pepp::tc::SectionDescriptor desc{.name = name, .flags = flags};
        // Compute the index in the ELF file which this section will become.
        desc.section_index = desc.section_base_index + ret.grouped_ir.size();
        open_section(desc);
      } else {
        if (existing_sec->first.flags != flags) {
          const auto message = CodegenError::to_string(CodegenError::UnaryError::Section_FlagsChanged, name);
          diag.add_message(line->location, message, Severity::Fatal);
        }
        // Always continue processing the current section to maximimize the number of errors that can be reported in one
        // pass.
        active = &*existing_sec;
      }
      break;
    }
    case DotAlign::TYPE: {
      auto as_align = std::static_pointer_cast<pepp::tc::DotAlign>(line);
      active->first.alignment =
          std::max(active->first.alignment, static_cast<u16>(as_align->argument.immediate_value()));
      break;
    }
    // A .ORG's padding is never listed.
    case DotOrg::TYPE: suppress_object_code(*line); break;
    default: break;
    }

    if (auto symbol_attr = line->typed_attribute<SymbolDeclaration>(); symbol_attr) {
      if (!symbol_attr->entry->is_singly_defined()) {
        const auto symbol = std::string(symbol_attr->entry->name);
        const auto message = CodegenError::to_string(CodegenError::UnaryError::Symbol_MultiplyDefined, symbol);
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
  return ret;
}

namespace {
// Returns the IRValue as an Operand, sharing any expression tree. Needed while RISC-V immediates hold IRValues.
pepp::tc::Operand operand_of(const pepp::ast::IRValue &value) {
  const auto size = static_cast<u8>(value.serialized_size());
  if (const auto *symbolic = dynamic_cast<const pepp::ast::Symbolic *>(&value))
    return pepp::tc::SymbolReference{.target = {symbolic->symbol().get(), 0}, .size = size};
  else if (const auto *expression = dynamic_cast<const pepp::ast::Expression *>(&value))
    return pepp::tc::Expression{.tree = &expression->tree(), .default_type = expression->default_type(), .size = size};
  const auto radix = dynamic_cast<const pepp::ast::SignedDecimal *>(&value) ? pepp::tc::Radix::SignedDecimal
                                                                            : pepp::tc::Radix::UnsignedDecimal;
  const auto *numeric = dynamic_cast<const pepp::ast::Numeric *>(&value);
  return pepp::tc::Immediate{.value = numeric ? numeric->value() : value.value_as<u64>(), .size = size, .radix = radix};
}

// Mark each conditional branch far whose symbol is undefined or in another section, since its distance is unknown
// until link time. The linker reports a near branch which cannot reach its symbol.
void mark_far_branches(std::vector<std::pair<pepp::tc::SectionDescriptor, pepp::tc::IRProgram>> &prog,
                       const pepp::core::symbol::LeafTable &symtab) {
  for (auto &[desc, ir] : prog)
    for (auto &line : ir) {
      if (line->type() != pepp::tc::BTypeIR::TYPE) continue;
      auto &branch = static_cast<pepp::tc::BTypeIR &>(*line);
      const auto target = branch.imm ? pepp::tc::symbol_offset(operand_of(*branch.imm), symtab) : std::nullopt;
      if (!target || target->symbol->is_constant()) continue;
      branch.far = target->symbol->is_undefined() || target->symbol->section_index != desc.section_index;
    }
}
} // namespace

pepp::tc::IRMemoryAddressTable<pepp::tc::RISCVAddress>
pepp::tc::riscv_assign_addresses(DiagnosticTable &diag, std::vector<std::pair<SectionDescriptor, IRProgram>> &prog,
                                 const pepp::core::symbol::LeafTable &symtab) {
  static const auto f = [](const pepp::tc::LinearIR *line) -> pepp::core::symbol::Type {
    auto isCode = dynamic_cast<const IntegerInstruction *>(&*line);
    return isCode ? pepp::core::symbol::Type::Code : pepp::core::symbol::Type::Object;
  };
  mark_far_branches(prog, symtab);
  return assign_addresses<RISCVAddress>(diag, prog, f);
}

namespace pepp::tc {
struct RISCVObjectVistitor : public RISCVIRVisitor {
  DiagnosticTable &diag;
  const IRMemoryAddressTable<RISCVAddress> &ir_to_address;
  // Mapping of addresses->this section's IR
  const LinesByAddress &lines_by_address;
  // The ELF index of the section being written.
  const u16 section_index;
  // On each call, out_bytes will be shortened by the size of the visited line;
  bits::span<u8> out_bytes;
  std::vector<Relocation> &relocations;
  IR2ObjectCodeMap &ir_to_object_code;
  const pepp::core::symbol::LeafTable &symtab;
  RISCVObjectVistitor(DiagnosticTable &, const IRMemoryAddressTable<RISCVAddress> &, const LinesByAddress &, u16,
                      bits::span<u8>, std::vector<Relocation> &, IR2ObjectCodeMap &,
                      const pepp::core::symbol::LeafTable &);
  // Integer instructions can delegate to a shared implementation.
  void emit_line(const IntegerInstruction *line);
  // The value to encode for a line's operand at address, recording the relocation it needs (if any). nullopt if the
  // operand is invalid, which has been reported.
  std::optional<u32> operand_field(const LinearIR &line, const Operand &value, ArgumentConstraint constraint,
                                   u32 address);
  // Returns the fixup value written into the field at address, or nullopt if the operand is invalid. fixups must not
  // be empty, and the first one selects the field. As in gas, a PC-relative fixup to a target defined in this section
  // has the value S + A - P. Every other fixup has the value 0, which the linker overwrites.
  std::optional<u32> fixup_value(const LinearIR &line, std::span<const Relocation> fixups, u32 address);
  // Encode a far branch as the inverted branch over a jal to the target.
  // This buys you a 20-bit PC-relative offset at the cost of 4 extra bytes. That JAL can then target a thunk to perform
  // a full 32-bit jump.
  void emit_far_branch(const BTypeIR *line);
  // The value inside %pcrel_hi() at a given address. Nullopt if target is not an auipc or if it does not use
  // %pcrel_hi().
  std::optional<SymbolOffset> pcrel_hi_value(u32 address) const;
  void visit(const EmptyLine *) override;
  void visit(const CommentLine *) override;
  void visit(const SymbolLine *) override;
  void visit(const RTypeIR *) override;
  void visit(const ITypeIR *) override;
  void visit(const STypeIR *) override;
  void visit(const BTypeIR *) override;
  void visit(const UTypeIR *) override;
  void visit(const JTypeIR *) override;
  void visit(const DotAlign *) override;
  void visit(const DotLiteral *) override;
  void visit(const DotBlock *) override;
  void visit(const DotEquate *) override;
  void visit(const DotSection *) override;
  void visit(const DotOrg *) override;
  void visit(const DotConditional *) override;
  void visit(const InlineMacroDefinition *) override;
  void visit(const MacroInstantiation *) override;
};

pepp::tc::RISCVObjectVistitor::RISCVObjectVistitor(DiagnosticTable &diag,
                                                   const IRMemoryAddressTable<RISCVAddress> &ir_to_address,
                                                   const LinesByAddress &lines_by_address, u16 section_index,
                                                   bits::span<u8> out_bytes, std::vector<Relocation> &relocs,
                                                   IR2ObjectCodeMap &ir_to_object_code,
                                                   const pepp::core::symbol::LeafTable &symtab)
    : diag(diag), ir_to_address(ir_to_address), lines_by_address(lines_by_address), section_index(section_index),
      out_bytes(out_bytes), relocations(relocs), ir_to_object_code(ir_to_object_code), symtab(symtab) {}

void pepp::tc::RISCVObjectVistitor::visit(const EmptyLine *) {
  // Does not generate object code
}

void pepp::tc::RISCVObjectVistitor::visit(const CommentLine *) {
  // Does not generate object code
}

void pepp::tc::RISCVObjectVistitor::visit(const SymbolLine *) {
  // Does not generate object code
}

namespace {
using RV = pepp::bts::RelocationsRISCV;
using K = pepp::tc::expr::Kind;
using pepp::tc::constant_plus_symbol_pattern;
using pepp::tc::symbol_pattern;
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
  pepp::tc::OperandPattern operand;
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
    // %pcrel symbol is the address of the initial auipc containing %pcrel_hi.
    {IRFormat::I, {call_of_symbol, "%pcrel_lo"}, RV::R_RISCV_PCREL_LO12_I},
    {IRFormat::S, {call_of_symbol, "%lo"}, RV::R_RISCV_LO12_S},
    {IRFormat::S, {call_of_constant_plus_symbol, "%lo"}, RV::R_RISCV_LO12_S},
    {IRFormat::S, {call_of_symbol, "%pcrel_lo"}, RV::R_RISCV_PCREL_LO12_S},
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

std::optional<IRFormat> format_of(const pepp::tc::LinearIR &line) {
  using Type = riscv::MnemonicDescriptor::Type;
  using Which = pepp::tc::DotLiteral::Which;
  if (const auto *instruction = dynamic_cast<const pepp::tc::IntegerInstruction *>(&line)) {
    switch (instruction->mnemonic.mn.type()) {
    case Type::B: return IRFormat::B;
    case Type::J: return IRFormat::J;
    case Type::U: return IRFormat::U;
    case Type::I: return IRFormat::I;
    case Type::S: return IRFormat::S;
    default: return std::nullopt;
    }
  } else if (const auto *literal = dynamic_cast<const pepp::tc::DotLiteral *>(&line)) {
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
  const pepp::tc::SimplifiedOperand &operand;
  u32 offset;
  std::vector<pepp::tc::Relocation> &out;

  void operator()(RV type) const { pepp::tc::append_relocations(type, operand, offset, out); }
  void operator()(const Difference &difference) const {
    // Append ADD before SUB, because fixup_value selects a field's value by the first type appended.
    pepp::tc::append_relocations(difference.add, operand, offset, out);
    const auto sub = bits::to_underlying(difference.sub);
    out.push_back(pepp::tc::Relocation{.target = {operand.symbols[1], 0}, .section_offset = offset, .type = sub});
  }
};

// If operand violates constraint then nullopt else value.
std::optional<u32> checked_value(pepp::tc::DiagnosticTable &diag, const pepp::tc::LinearIR &line,
                                 const pepp::tc::Operand &value, const pepp::core::symbol::LeafTable &symtab,
                                 pepp::tc::ArgumentConstraint constraint) {
  if (!pepp::tc::validate_argument(diag, line, value, symtab, constraint, 32)) return std::nullopt;
  return pepp::tc::value_as<u32>(value, symtab);
}
} // namespace

std::optional<u32> pepp::tc::RISCVObjectVistitor::operand_field(const LinearIR &line, const Operand &value,
                                                                ArgumentConstraint constraint, u32 address) {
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
    const auto message = CodegenError::to_string(CodegenError::NullaryError::Argument_NotRelocatable);
    diag.add_message(line.location, message, Severity::Error);
    return std::nullopt;
  } else return checked_value(diag, line, value, symtab, constraint);
}

std::optional<u32> pepp::tc::RISCVObjectVistitor::fixup_value(const LinearIR &line, std::span<const Relocation> fixups,
                                                              u32 address) {
  using enum RV;
  const auto type = static_cast<RV>(fixups.front().type);
  const auto &target = fixups.front().target;
  const auto known = [&](const SymbolOffset &symbol) {
    return !symbol.symbol->is_undefined() && symbol.symbol->section_index == section_index;
  };
  const auto distance = [&](const SymbolOffset &symbol, u32 from) {
    return static_cast<u32>(symbol.symbol->value->value()() + symbol.addend - from);
  };
  switch (type) {
  // The linker computes a %pcrel_lo from its auipc's %pcrel_hi, so the symbol must be such an auipc.
  case R_RISCV_PCREL_LO12_I: [[fallthrough]];
  case R_RISCV_PCREL_LO12_S: {
    const auto auipc = target.symbol->is_undefined() ? 0 : target.symbol->value->value()() + target.addend;
    const auto hi = target.symbol->is_undefined() ? std::nullopt : pcrel_hi_value(auipc);
    if (!hi) {
      const auto message = CodegenError::to_string(CodegenError::NullaryError::Argument_UnpairedPcrelLo);
      diag.add_message(line.location, message, Severity::Error);
      return std::nullopt;
    }
    return known(*hi) ? distance(*hi, auipc) & 0xFFF : 0;
  }
  // An auipc holds the upper 20 bits, rounded up when the lower 12 bits will sign-extend negative.
  case R_RISCV_CALL_PLT: [[fallthrough]];
  case R_RISCV_PCREL_HI20: return known(target) ? ((distance(target, address) + 0x800) >> 12) & 0xF'FFFF : 0;
  case R_RISCV_BRANCH: [[fallthrough]];
  case R_RISCV_JAL: [[fallthrough]];
  case R_RISCV_32_PCREL: return known(target) ? distance(target, address) : 0;
  default: return 0;
  }
}

std::optional<pepp::tc::SymbolOffset> pepp::tc::RISCVObjectVistitor::pcrel_hi_value(u32 address) const {
  if (const auto found = lines_by_address.find(address); found == lines_by_address.end()) return std::nullopt;
  else if (const auto *instr = dynamic_cast<const UTypeIR *>(found->second); !instr || !instr->imm) return std::nullopt;
  else if (const auto operand = simplify_operand(operand_of(*instr->imm), symtab); !operand) return std::nullopt;
  else if (const auto *rule = find_fixup_rule<FixupRule>(fixup_rules, IRFormat::U, *operand); !rule)
    return std::nullopt;
  else if (const auto *type = std::get_if<RV>(&rule->fixup); !type || *type != RV::R_RISCV_PCREL_HI20)
    return std::nullopt;
  else return operand->target();
}

void pepp::tc::RISCVObjectVistitor::emit_line(const IntegerInstruction *line) {
  // Delegate to Mnemonic, which will merge pre-filled fields with provided values.
  u32 imm = line->imm ? line->imm->value_as<u32>() : u32(0);
  // An argument which cannot be encoded is reported, and encoded as 0.
  if (const auto constraint = riscv_argument_constraint(*line); line->imm && constraint)
    imm = operand_field(*line, operand_of(*line->imm), *constraint, ir_to_address.at(line).address).value_or(0);
  riscv::Values vals{.rs1 = line->rs1, .rs2 = line->rs2, .rd = line->rd, .imm = imm};
  auto encoded = line->mnemonic.mn.encode(vals).bits();
  bits::span<const u8> span{(const u8 *)&encoded, 4};
  bits::memcpy_endian(out_bytes.first(4), bits::Order::LittleEndian, span, bits::hostOrder());
  ir_to_object_code.container.emplace_back(IR2ObjectPair{line, out_bytes.first(4)});
  out_bytes = out_bytes.subspan(4);
}

void pepp::tc::RISCVObjectVistitor::visit(const RTypeIR *line) { emit_line(line); }
void pepp::tc::RISCVObjectVistitor::visit(const ITypeIR *line) { emit_line(line); }
void pepp::tc::RISCVObjectVistitor::visit(const STypeIR *line) { emit_line(line); }
void pepp::tc::RISCVObjectVistitor::visit(const BTypeIR *line) { line->far ? emit_far_branch(line) : emit_line(line); }

void pepp::tc::RISCVObjectVistitor::emit_far_branch(const BTypeIR *line) {
  using enum RV;
  const u32 address = ir_to_address.at(line).address;
  // Flipping funct3's low bit inverts every branch condition (e.g., beq to bne).
  const u32 skip = line->mnemonic.mn.encode(riscv::Values{.rs1 = line->rs1, .rs2 = line->rs2, .imm = 8}).bits();
  const u32 inverted_branch = skip ^ (1u << 12);
  // mark_far_branches only marks a branch to a symbol, so the jal always has a relocation.
  const auto target = symbol_offset(operand_of(*line->imm), symtab);
  if (!target) throw std::logic_error("Far branch has no symbolic target");
  const auto first = relocations.size();
  // Create a relocation for the JAL rather than the B.
  relocations.push_back(
      Relocation{.target = *target, .section_offset = address + 4, .type = bits::to_underlying(R_RISCV_JAL)});
  // The linker overwrites the jal's fixup value.
  const auto offset = fixup_value(*line, std::span(relocations).subspan(first), address + 4).value_or(0);
  const u32 jal = riscv::J.encode(riscv::Values{.imm = offset}).bits();
  bits::memcpy_endian(out_bytes.first(4), bits::Order::LittleEndian, inverted_branch);
  bits::memcpy_endian(out_bytes.subspan(4).first(4), bits::Order::LittleEndian, jal);
  ir_to_object_code.container.emplace_back(IR2ObjectPair{line, out_bytes.first(8)});
  out_bytes = out_bytes.subspan(8);
}
void pepp::tc::RISCVObjectVistitor::visit(const UTypeIR *line) { emit_line(line); }
void pepp::tc::RISCVObjectVistitor::visit(const JTypeIR *line) { emit_line(line); }

void pepp::tc::RISCVObjectVistitor::visit(const DotAlign *line) {
  auto addr_info = ir_to_address.at(line);
  std::ranges::fill(out_bytes.first(addr_info.size), 0);
  ir_to_object_code.container.emplace_back(IR2ObjectPair{line, out_bytes.first(addr_info.size)});
  out_bytes = out_bytes.subspan(addr_info.size);
}

void pepp::tc::RISCVObjectVistitor::visit(const DotLiteral *line) {
  auto addr_info = ir_to_address.at(line);
  auto &value = *line->argument.operand;
  const auto bytes = out_bytes.first(addr_info.size);
  // RV32 is little-endian.
  if (const auto constraint = riscv_argument_constraint(*line); !constraint)
    (void)serialize(value, symtab, bytes, bits::Order::LittleEndian);
  else
    bits::memcpy_endian(bytes, bits::Order::LittleEndian,
                        operand_field(*line, value, *constraint, addr_info.address).value_or(0));

  ir_to_object_code.container.emplace_back(IR2ObjectPair{line, bytes});
  out_bytes = out_bytes.subspan(addr_info.size);
}

void pepp::tc::RISCVObjectVistitor::visit(const DotBlock *line) {
  auto addr_info = ir_to_address.at(line);
  std::ranges::fill(out_bytes.first(addr_info.size), 0);
  ir_to_object_code.container.emplace_back(IR2ObjectPair{line, out_bytes.first(addr_info.size)});
  out_bytes = out_bytes.subspan(addr_info.size);
}

void pepp::tc::RISCVObjectVistitor::visit(const DotEquate *) {
  // Does not generate object code
}

void pepp::tc::RISCVObjectVistitor::visit(const DotSection *) {
  // Does not generate object code
}

void pepp::tc::RISCVObjectVistitor::visit(const DotOrg *line) {
  // Suppress address if no object code is generated.
  const auto found = ir_to_address.find(line);
  if (found == ir_to_address.end()) return;
  const auto size = found->second.size;
  std::ranges::fill(out_bytes.first(size), 0);
  ir_to_object_code.container.emplace_back(IR2ObjectPair{line, out_bytes.first(size)});
  out_bytes = out_bytes.subspan(size);
}

void pepp::tc::RISCVObjectVistitor::visit(const DotConditional *) {
  // Does not generate object code
}

void pepp::tc::RISCVObjectVistitor::visit(const InlineMacroDefinition *) {
  // Does not generate object code
}

void pepp::tc::RISCVObjectVistitor::visit(const MacroInstantiation *) {
  // Flattened before generating object code
}

} // namespace pepp::tc
std::optional<pepp::tc::ArgumentConstraint> pepp::tc::riscv_argument_constraint(const LinearIR &line) {
  using Which = DotLiteral::Which;
  using Destination = riscv::Operand::Destination;
  using enum expr::Signedness;
  if (const auto *literal = dynamic_cast<const DotLiteral *>(&line)) {
    switch (literal->which) {
    case Which::ASCII: return std::nullopt;
    case Which::Byte1: return ArgumentConstraint{8, Bits};
    case Which::Byte2: [[fallthrough]];
    case Which::Address2: return ArgumentConstraint{16, Bits};
    case Which::Byte4: return ArgumentConstraint{32, Bits};
    }
  } else if (const auto *instruction = dynamic_cast<const IntegerInstruction *>(&line)) {
    const auto &desc = instruction->mnemonic.mn;
    // Fence orderings are decoded by the parser rather than written as a value.
    if (desc.width_imm() == 0 || desc.sources(Destination::PRED) || desc.sources(Destination::SUCC))
      return std::nullopt;
    else if (desc.sources(Destination::SHAMT)) return ArgumentConstraint{5, Unsigned};
    // `lui rd, 0x65` writes the argument as given, while branch and jump targets drop their implicit low bit.
    else if (desc.type() == riscv::MnemonicDescriptor::Type::U) return ArgumentConstraint{desc.width_imm(), Unsigned};
    const u8 shift = desc.imm_shift();
    return ArgumentConstraint{static_cast<u8>(desc.width_imm() + shift), Signed, static_cast<u8>(1 << shift)};
  }
  return std::nullopt;
}

pepp::tc::ProgramObjectCodeResult
pepp::tc::riscv_to_object_code(DiagnosticTable &diag, const IRMemoryAddressTable<RISCVAddress> &addresses,
                               std::vector<std::pair<SectionDescriptor, IRProgram>> &prog,
                               const pepp::core::symbol::LeafTable &symtab) {
  return to_object_code<RISCVAddress, RISCVObjectVistitor>(diag, addresses, prog, symtab);
}

pepp::tc::ElfResult pepp::tc::riscv_to_elf(std::vector<std::pair<SectionDescriptor, IRProgram>> &prog,
                                           const IRMemoryAddressTable<RISCVAddress> &addrs,
                                           const ProgramObjectCodeResult &object_code,
                                           const pepp::core::symbol::LeafTable &symbols, const DebugLineFiles &files,
                                           const std::vector<std::shared_ptr<const InlineMacroDefinition>> &macros,
                                           bits::span<const Listing> listings) {
  using namespace pepp::bts;
  SPDLOG_INFO("Creating RISC-V ELF");
  auto ret = sections_to_elf(ElfBits::b32, ElfEndian::le, ElfMachineType::EM_RISCV, prog, object_code, symbols);

  // RV32 addresses are 4 bytes.
  const auto r_riscv_32 = bits::to_underlying(RelocationsRISCV::R_RISCV_32);
  ret.source_lines = write_debug_info(ret.elf, 4, r_riscv_32, r_riscv_32, prog, addrs, symbols, listings, files,
                                      macros);
  return ret;
}
