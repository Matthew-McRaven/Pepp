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

#pragma once

#include <algorithm>
#include <array>
#include <list>
#include <map>
#include <memory>
#include <numeric>
#include <optional>
#include <ranges>
#include <span>
#include <string_view>
#include <type_traits>
#include <vector>
#include "core/compile/ir_linear/attr_comment.hpp"
#include "core/compile/ir_linear/line_dot.hpp"
#include "core/compile/ir_linear/line_symbol.hpp"
#include "core/compile/ir_value/symbolic.hpp"
#include "core/compile/symbol/entry.hpp"
#include "core/compile/symbol/value.hpp"
#include "core/formats/elf/packed_storage.hpp"
#include "core/langs/asmb/diagnostic_table.hpp"
#include "core/langs/asmb/ir_constraints.hpp"
#include "core/langs/asmb/ir_program.hpp"
#include "core/langs/expr/ir.hpp"
#include "fmt/format.h"

namespace pepp::tc {
namespace detail {
struct SectionOffsets {
  size_t object_code_offset = 0, object_code_size = 0;
};
} // namespace detail

inline bool is_org(const LinearIR &line) {
  return line.type() == DotOrg::TYPE && static_cast<const DotOrg &>(line).behavior == DotOrg::Behavior::ORG;
}

// For all symbol-only lines, find the next line which generates object code and assign it to the SymbolLine's target
// pointer. If the target declares a symbol, the symbol-only lines will prefer to alias the symbol directly. If the line
// does not declare a symbol, then it mirrors the target's properties (size, type, value). If there is no "next line"
// before the next .ORG or the end of the section then the target will be nullptr and we will need special handling in
// assign_addresses. If a label is placed at the end of a section that is re-opened later, the symbol-only line should
// target lines in the re-opened section.
inline void link_symbol_lines(IRProgram &section) {
  // Symbol-only lines since the last line which generated object code.
  std::vector<SymbolLine *> waiting;
  const auto resolve = [&](const LinearIR *target) {
    // Does the target declare a symbol?
    const auto declared = target ? target->typed_attribute<SymbolDeclaration>() : nullptr;
    for (auto *line : waiting) {
      if (declared) {
        line->symbol.entry->value = std::make_shared<pepp::core::symbol::AliasValue>(sizeof(u32), declared->entry);
        line->target = nullptr;
      } else line->target = target;
    }
    waiting.clear();
  };
  for (const auto &line : section) {
    using enum LinearIRType;
    if (line->type() == static_cast<int>(Symbol)) waiting.push_back(static_cast<SymbolLine *>(line.get()));
    // Do not target across .ORGs
    else if (is_org(*line)) resolve(nullptr);
    else if (line->object_size(0).has_value()) resolve(line.get());
  }
  resolve(nullptr);
}

using LineToSymbolType = pepp::core::symbol::Type(const pepp::tc::LinearIR *);

struct SectionDescriptor {
  std::string name;
  pepp::tc::SectionFlags flags;
  u16 alignment = 1, org_count = 0;
  std::optional<u16> base_address = std::nullopt;
  u32 low_address = 0, high_address = 0;
  // Number of bytes that will be written out to ELF file.
  // Not high_address-low_address because .ORG can mess with address!
  u32 byte_count = 0;
  // Symbols need to know which section they are going to be relocated against.
  // Rather than wait until the elf file has been generated, we can verify (through source code inspection!) the number
  // that will be assigned to the first non-ELF-plumbing section.
  // Then, splitting to sections can increment this counter AND update the symbol declaration's links.
  static constexpr u16 section_base_index = 2; // After the null section and .shstrtab.
  u16 section_index = section_base_index;
};

inline void suppress_object_code(LinearIR &line) {
  if (!object_code_suppressed(line)) line.insert(std::make_unique<SuppressObjectCode>());
}

// Hide all "Z" sections object code from the listing.
inline void suppress_zeroed_object_code(std::vector<std::pair<SectionDescriptor, IRProgram>> &prog) {
  for (auto &[desc, ir] : prog)
    if (desc.flags.z)
      for (auto &line : ir) suppress_object_code(*line);
}

// Hide the object code of every line before the first .BURN, in program order.
inline void suppress_object_code_before_burn(IRProgram &prog) {
  const auto is_burn = [](const auto &line) {
    return line->type() == DotOrg::TYPE && static_cast<const DotOrg &>(*line).behavior == DotOrg::Behavior::BURN;
  };
  const auto burn = std::ranges::find_if(prog, is_burn);
  if (burn == prog.end()) return;
  for (auto it = prog.begin(); it != burn; ++it) suppress_object_code(**it);
}

// Each section's IR lines are asigned addresses in program order from an initial base address. Each section has an
// independent location counter and .ORG is only allowed to move the location counter forward.
template <typename Address>
IRMemoryAddressTable<Address> assign_addresses(DiagnosticTable &diag,
                                               std::vector<std::pair<SectionDescriptor, IRProgram>> &prog,
                                               LineToSymbolType line_to_symbol,
                                               typename Address::Type initial_base_address = 0) {
  using addr_t = typename Address::Type;
  static const auto max_address = std::numeric_limits<addr_t>::max();
  static const u64 MODULUS = static_cast<u64>(max_address) + 1;

  for (auto &[desc, ir] : prog) link_symbol_lines(ir);

  // Pre-allocate vector according to the total size of the IR lines in all sections.
  // This overrserves storage---not all IR lines generate object code---but is a stable upper bound and avoid
  // reallocation in the address-assignment loop.
  i64 size = 0;
  for (const auto &[desc, ir] : prog) size += ir.size();
  // ITEMS ARE NOT INSERTED IN SORTED ORDER. DO NOT USE AS A MAP UNTIL SORTING.
  // Since all IR lines across all PepIRProgram have unique (C++) addresses, we can blindly append and sort later.
  // This gives O(1) insert rather than  n* O(nlgn) with the requirement for a manual sort before returning.
  IRMemoryAddressTable<Address> ret;
  ret.container.reserve(size);

  for (const auto &[desc, ir] : prog)
    for (const auto &line : ir)
      if (line->type() == DotOrg::TYPE && !is_org(*line))
        diag.add_message(line->source_interval, ".BURN is not supported", Severity::Fatal);

  for (auto &[sec_desc, ir] : prog) {
    addr_t base_address = initial_base_address;
    sec_desc.low_address = base_address;
    for (auto &line : ir) {
      auto maybe_size = line->object_size(base_address);
      u16 symbol_base = base_address, size = maybe_size.value_or(0);

      // Perform special handling for non-code-generating dot commands
      using Type = LinearIRType;
      switch (line->type()) {
      case (int)Type::DotOrg: {
        if (!is_org(*line)) break;
        const addr_t target = std::static_pointer_cast<DotOrg>(line)->argument.value->template value_as<addr_t>();
        if (target < base_address) {
          const auto message =
              fmt::format("cannot move location counter backwards (from {:#x} to {:#x})", base_address, target);
          diag.add_message(line->source_interval, message, Severity::Error);
          break;
        }
        base_address = target;
        symbol_base = target;
        // A .ORG before any object code moves the start of its section.
        if (sec_desc.byte_count == 0) sec_desc.low_address = base_address;
        break;
      }
      // The parser values an equate's symbol, which must not be clobbered with an address below.
      case (int)Type::DotEquate: continue;
      default: break;
      }

      if (!maybe_size.has_value()) continue;
      ret.container.emplace_back(line.get(), Address(base_address, size));
      // Must explicitly handle address wrap-around, because math inside set address widens implicitly.
      base_address = (base_address + size) % MODULUS;
      sec_desc.byte_count += size;

      // A location counter which aliases the line's label imlicitly has the line's address
      if (auto counter = line->template typed_attribute<LocationCounterDeclaration>();
          counter && !dynamic_cast<const pepp::core::symbol::AliasValue *>(counter->entry->value.get()))
        counter->entry->value = std::make_shared<pepp::core::symbol::LocationValue>(
            size, sizeof(addr_t), symbol_base, 0, pepp::core::symbol::Type::LocationCounter);
      if (auto line_symbol = line->template typed_attribute<SymbolDeclaration>(); line_symbol) {
        // Do not update the value of a symbol which aliases another.
        if (dynamic_cast<const pepp::core::symbol::AliasValue *>(line_symbol->entry->value.get())) continue;
        const pepp::core::symbol::Type type = line_to_symbol(line.get());
        line_symbol->entry->value =
            std::make_shared<pepp::core::symbol::LocationValue>(size, sizeof(addr_t), symbol_base, 0, type);
      }
    }
    sec_desc.high_address = base_address;
  }

  // Establish flat_map invariant, which is that the container is sorted.
  std::sort(ret.container.begin(), ret.container.end(), detail::IRComparator<Address>{});

  // Resolve all values of symbol-only lines.
  for (const auto &[desc, ir] : prog) {
    using VL = pepp::core::symbol::LocationValue;
    // Track the most recently seen address to handle the case where a symbol-only line is the last line in a section.
    auto end = desc.low_address;
    for (const auto &line : ir) {
      if (line->type() == static_cast<int>(LinearIRType::Symbol)) {
        auto *as_symbol = static_cast<SymbolLine *>(line.get());
        auto &value = as_symbol->symbol.entry->value;
        // If this symbol aliases another, do not overwrite its value.
        if (dynamic_cast<const pepp::core::symbol::AliasValue *>(value.get())) continue;
        // When this line is not at the end of the section (target!=nullptr), use the target line's properties.
        else if (as_symbol->target && ret.count(as_symbol->target) != 0) {
          const auto &t = ret.at(as_symbol->target);
          value = std::make_shared<VL>(t.size, sizeof(addr_t), t.address, 0, line_to_symbol(as_symbol->target));
        }
        // Lines at the current section should use the most recently seen address. Arbitrarily decide that the size==0.
        else
          value = std::make_shared<VL>(0, sizeof(addr_t), end, 0, line_to_symbol(as_symbol));
      }
      // Not a symbol line; update the end address
      else if (ret.count(line.get()) != 0) {
        const auto &placed = ret.at(line.get());
        end = placed.address + placed.size;
      }
    }
  }
  return ret;
}

// Create a lookup data structure that converts IR pointers back to the generated object code.
// Since IR no longer know their own address, we need to cache the object code because it cannot easily be regenerated.
using IR2ObjectPair = std::pair<const LinearIR *, std::span<u8>>;
struct IR2ObjectComparator {
  bool operator()(const IR2ObjectPair &lhs, const IR2ObjectPair &rhs) const { return lhs.first < rhs.first; }
  bool operator()(LinearIR *const lhs, LinearIR *const rhs) const { return lhs < rhs; }
  bool operator()(const LinearIR *const lhs, const LinearIR *const rhs) const { return lhs < rhs; }
};
using IR2ObjectCodeMap = fc::flat_map<std::vector<IR2ObjectPair>, IR2ObjectComparator>;

struct SymbolOffset {
  // Equivalent to hi bytes of r_info, which contain the symbol against which relocation is performed.
  std::shared_ptr<pepp::core::symbol::Entry> symbol;
  i64 addend = 0; // Constant from `symbol + constant`; added to the addend the ELF writer derives for the symbol.
};

struct Relocation {
  SymbolOffset target; // S + A
  u32 section_offset;  // Offset into a section's object code (in bytes) of the field which needs relocation.
  u32 type;            // Architecture specific, e.g., RelocationsPep.
};

// True if value depends on a symbol which can move (e.g., a label or undefined symbol) or it uses a relocation
// function (%pcrel).
bool value_needs_relocation(pepp::ast::IRValue &value);

// Describe an operand which needs relocation, e.g., %hi(constant + symbol) is {Constant, Symbolic, Add, Call} with
// function "%hi".
struct OperandPattern {
  std::span<const expr::Kind> kinds;
  std::string_view function = {}; // If non-empty, the root of the tree must be a call to this function.
};
inline constexpr std::array symbol_kinds{expr::Kind::Symbolic};
inline constexpr std::array constant_plus_symbol_kinds{expr::Kind::Constant, expr::Kind::Symbolic, expr::Kind::Add};
// All architectures can relocate patterns `symbol` and `constant + symbol`.
inline constexpr OperandPattern symbol_pattern{.kinds = symbol_kinds};
inline constexpr OperandPattern constant_plus_symbol_pattern{.kinds = constant_plus_symbol_kinds};

// An IR operand whose tree has been maximally reduced.
struct SimplifiedOperand {
  expr::Tree tree; // Empty for a lone symbol.
  // The tree's first symbols in postfix order, or nullptr.
  std::array<std::shared_ptr<pepp::core::symbol::Entry>, 2> symbols;
  i64 addend = 0; // The tree's constant, sign-extended.

  // Return true if the tree
  // A lone symbol is treated as expr::Kind::Identifier.
  bool matches(const OperandPattern &pattern) const;
  // Must have matched a pattern which holds a symbol.
  SymbolOffset target() const { return SymbolOffset{symbols[0], addend}; }
};
// Returns nullopt if value is neither a symbol nor an expression.
std::optional<SimplifiedOperand> simplify_operand(pepp::ast::IRValue &value);
// value as `symbol [+ constant]` where symbol may be a constant.
std::optional<SymbolOffset> symbol_offset(pepp::ast::IRValue &value);

// Append the relocation of type against operand's `[constant +] symbol` at offset.
template <typename Type>
  requires std::is_enum_v<Type>
void append_relocations(Type type, const SimplifiedOperand &operand, u32 offset, std::vector<Relocation> &out) {
  out.push_back(Relocation{.target = operand.target(), .section_offset = offset, .type = bits::to_underlying(type)});
}

// Each architecture keeps a table of fixup rules, sorted by IR format. Returns the first rule of format whose pattern
// matches operand, or nullptr if none match.
template <typename Rule, typename IRFormat>
const Rule *find_fixup_rule(std::span<const Rule> rules, IRFormat format, const SimplifiedOperand &operand) {
  for (const auto &rule : std::ranges::equal_range(rules, format, {}, &Rule::format))
    if (operand.matches(rule.operand)) return &rule;
  return nullptr;
}

// If value cannot be encoded under the given constraint, report a diagnostic and return false. If narrowing_relocation
// then overly large values are allowed, but will need a relocation.
bool validate_argument(DiagnosticTable &diag, const LinearIR &line, pepp::ast::IRValue &value,
                       ArgumentConstraint constraint, u8 address_bits, bool narrowing_relocation = false);
// As above, for a value computed at codegen, e.g. a branch's offset to its target.
bool validate_value(DiagnosticTable &diag, const LinearIR &line, expr::Value value, ArgumentConstraint constraint);
// Due to limitations of current assembler, relocatable outputs must disallow .ORG and .BURN
void reject_absolute_placement(DiagnosticTable &diag, const IRProgram &prog);

struct ProgramObjectCodeResult {
  IR2ObjectCodeMap ir_to_object_code;
  // Indexed like prog, with each sections' relocations kept in insertion order.
  std::vector<std::vector<Relocation>> relocations;
  // A common arena for all sections' object code.
  std::shared_ptr<pepp::bts::BlockStorage> object_code;
  // Use section indicies from original "prog" and provides only the object code for a particular section descriptor.  Z
  // sections have no bytes, so their slices are empty.
  std::vector<pepp::bts::BlockStorage::BlockStorageSlice> section_slices;
};

// The lines of one section which occupy memory, sorted by address. Zero-sized lines (e.g., labels) share an address
// with the line after them, so they are omitted.
using LinesByAddress = fc::vector_map<u32, const LinearIR *>;

// Values which do not fit their field are reported to diag, and their bytes are left as zeros.
template <typename Address, typename Visitor, typename... Extra>
ProgramObjectCodeResult to_object_code(DiagnosticTable &diag, const IRMemoryAddressTable<Address> &addresses,
                                       std::vector<std::pair<SectionDescriptor, IRProgram>> &prog,
                                       const Extra &...extra) {
  ProgramObjectCodeResult ret;
  std::vector<detail::SectionOffsets> offsets(prog.size(), detail::SectionOffsets{});
  u64 object_size = 0, ir_count = 0;
  for (u32 it = 0; it < prog.size(); it++) {
    const auto &sec = prog[it];
    if (sec.first.flags.z) continue; // No bytes in ELF for Z section; no relocations possible.
    offsets[it].object_code_size = sec.first.byte_count;
    offsets[it].object_code_offset = object_size;
    object_size += sec.first.byte_count;
    ir_count += sec.second.size();
  }
  ret.object_code = std::make_shared<pepp::bts::BlockStorage>();
  ret.object_code->allocate(object_size);
  ret.ir_to_object_code.container.reserve(ir_count);
  ret.section_slices.reserve(prog.size());
  ret.relocations.resize(prog.size());

  for (u32 it = 0; it < prog.size(); it++) {
    const auto &[sec, ir] = prog[it];
    const auto &offset = offsets[it];
    auto &slice = ret.section_slices.emplace_back(ret.object_code, offset.object_code_offset, offset.object_code_size);
    if (sec.flags.z) continue;
    LinesByAddress lines_by_address;
    for (const auto &line : ir)
      if (const auto found = addresses.find(line.get()); found != addresses.end() && found->second.size > 0)
        lines_by_address.container.emplace_back(found->second.address, line.get());
    // Establish flat-map invariant
    std::sort(lines_by_address.container.begin(), lines_by_address.container.end());
    Visitor visitor(diag, addresses, lines_by_address, sec.low_address, slice.get(0, slice.size()), ret.relocations[it],
                    ret.ir_to_object_code, extra...);
    for (const auto &line : ir) visitor.accept(line.get());
  }

  //  Establish flat-map invariant
  std::sort(ret.ir_to_object_code.container.begin(), ret.ir_to_object_code.container.end(), IR2ObjectComparator{});
  return ret;
}
} // namespace pepp::tc
