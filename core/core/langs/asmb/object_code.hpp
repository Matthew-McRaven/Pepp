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
#include <limits>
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
#include "core/compile/diagnostic/diagnostic_table.hpp"
#include "core/compile/ir_machine/line/directive.hpp"
#include "core/compile/ir_machine/line/symbol.hpp"
#include "core/compile/ir_machine/operand.hpp"
#include "core/compile/symbol/entry.hpp"
#include "core/compile/symbol/symbol_table.hpp"
#include "core/formats/elf/packed_storage.hpp"
#include "core/langs/asmb/ir_constraints.hpp"
#include "core/langs/asmb/ir_program.hpp"
#include "core/langs/expr/tree.hpp"
#include "fmt/format.h"

namespace pepp::tc::asmb {
namespace detail {
struct SectionOffsets {
  size_t object_code_offset = 0, object_code_size = 0;
};

// Returns true if the total section size fits the address space and sh_size, otherwise reports a fatal error.
template <typename Address> bool check_total_size(DiagnosticTable &diag, const std::vector<Section> &prog) {
  // A 32-bit ELF sh_size holds at most 2^32 - 1.
  constexpr u64 limit = std::min<u64>(u64{std::numeric_limits<typename Address::Type>::max()} + 1,
                                      std::numeric_limits<u32>::max());
  // Z sections occupy addresses, so add their sizes too.
  u64 total = 0;
  for (const auto &[desc, ir] : prog) total += desc.byte_count;
  if (total <= limit) return true;
  using support::Location;
  // No one line is at fault, so the error covers the whole file.
  diag.add_message(support::LocationInterval(Location(0, 0), Location(Location::MAX, Location::MAX)),
                   fmt::format("object code must fit within {} bytes.", limit), Severity::Fatal);
  return false;
}
} // namespace detail

inline bool is_org(const MachineIR &line) {
  return line.type() == OrgDirective::TYPE && static_cast<const OrgDirective &>(line).which == OrgDirective::Which::ORG;
}

// For all symbol-only lines, find the next line which generates object code and assign it to the SymbolLine's target
// pointer. If there is no "next line" before the next .ORG or the end of the section then the target will be nullptr
// and we will need special handling in assign_addresses. If a label is placed at the end of a section that is re-opened
// later, the symbol-only line should target lines in the re-opened section.
inline void link_symbol_lines(std::vector<MachineIR *> &section) {
  // Symbol-only lines since the last line which generated object code.
  std::vector<SymbolLine *> waiting;
  const auto resolve = [&](const MachineIR *target) {
    for (auto *line : waiting) line->target = target;
    waiting.clear();
  };
  for (const auto &line : section) {
    using enum MachineIR::Type;
    if (line->type() == static_cast<int>(Symbol)) waiting.push_back(static_cast<SymbolLine *>(line));
    // Do not target across .ORGs
    else if (is_org(*line)) resolve(nullptr);
    else if (line->object_code_size(0).has_value()) resolve(line);
  }
  resolve(nullptr);
}

inline void suppress_object_code(MachineIR &line) {
  using namespace bits;
  line.line_flags |= MachineIR::Flags::ObjectCodeSuppressed;
}

// Hide all "Z" sections object code from the listing.
inline void suppress_zeroed_object_code(std::vector<Section> &prog) {
  for (auto &[desc, ir] : prog)
    if (desc.flags.z)
      for (auto &line : ir) suppress_object_code(*line);
}

// Hide the object code of every line before the first .BURN, in program order.
inline void suppress_object_code_before_burn(std::vector<MachineIR *> &prog) {
  const auto is_burn = [](const auto &line) {
    return line->type() == OrgDirective::TYPE &&
           static_cast<const OrgDirective &>(*line).which == OrgDirective::Which::BURN;
  };
  const auto burn = std::ranges::find_if(prog, is_burn);
  if (burn == prog.end()) return;
  for (auto it = prog.begin(); it != burn; ++it) suppress_object_code(**it);
}

inline void assign_location_counter(const MachineIR &line, u16 section, u32 address) {
  const auto *counter = line.typed_attribute<LocationCounterDeclaration>();
  // An alias of the line's label already has the address.
  if (!counter || std::holds_alternative<pepp::core::symbol::Alias>(counter->entry->value)) return;
  counter->entry->value =
      pepp::core::symbol::Location{.section = section, .address = address, .size = 0, .is_code = false};
}

// Assign each line its offset into its section. If the size of a line changes, call this again.
template <typename Address>
IRMemoryAddressTable<Address> assign_addresses(DiagnosticTable &diag, std::vector<Section> &prog,
                                               bool (*is_code)(const MachineIR &)) {
  using pepp::core::symbol::Location;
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
  // Since all IR lines across all sections have unique (C++) addresses, we can blindly append and sort later.
  // This gives O(1) insert rather than  n* O(nlgn) with the requirement for a manual sort before returning.
  IRMemoryAddressTable<Address> ret;
  ret.container.reserve(size);

  for (u16 section = 0; section < prog.size(); ++section) {
    auto &[sec_desc, ir] = prog[section];
    addr_t base_address = 0;
    sec_desc.byte_count = 0;
    for (auto &line : ir) {
      auto maybe_size = line->object_code_size(base_address);
      const addr_t symbol_base = base_address;
      const auto size = maybe_size.value_or(0);

      // Perform special handling for non-code-generating directives
      using Type = MachineIR::Type;
      switch (line->type()) {
      case (int)Type::OrgDirective: {
        if (!is_org(*line)) break;
        const addr_t target = static_cast<addr_t>(immediate_value(static_cast<OrgDirective *>(line)->argument));
        if (target < base_address) {
          const auto message =
              fmt::format("cannot move location counter backwards (from {:#x} to {:#x})", base_address, target);
          diag.add_message(line->location, message, Severity::Error);
          continue;
        }
        // Pad to the target, so that offsets into the section's object code equal its addresses.
        const addr_t padding = target - base_address;
        if (padding > 0) ret.container.emplace_back(line, Address(base_address, padding, sec_desc.section_index));
        sec_desc.byte_count += padding;
        base_address = target;
        continue;
      }
      // Give the "." in ".-f" the byte_count, since base_address wraps to 0 at the end of a full Pep section.
      case (int)Type::SizeDirective: assign_location_counter(*line, section, sec_desc.byte_count); continue;
      // The parser sets an equate's value, so assign only its location counter.
      case (int)Type::EquateDirective: assign_location_counter(*line, section, base_address); continue;
      default: break;
      }

      if (!maybe_size.has_value()) continue;
      ret.container.emplace_back(line, Address(base_address, size, sec_desc.section_index));
      // Must explicitly handle address wrap-around, because math inside set address widens implicitly.
      base_address = (base_address + size) % MODULUS;
      sec_desc.byte_count += size;

      assign_location_counter(*line, section, symbol_base);
      if (auto line_symbol = line->template typed_attribute<SymbolDeclaration>(); line_symbol)
        line_symbol->entry->value = Location{
            .section = section, .address = symbol_base, .size = static_cast<u32>(size), .is_code = is_code(*line)};
    }
  }

  // Establish flat_map invariant, which is that the container is sorted.
  std::ranges::sort(ret.container, {}, &IRMemoryAddressPair<Address>::first);

  // Resolve all values of symbol-only lines, and give each a size-0 entry that places it in its section.
  std::vector<IRMemoryAddressPair<Address>> symbol_lines;
  for (u16 section = 0; section < prog.size(); ++section) {
    const auto &[desc, ir] = prog[section];
    // Track the most recently seen address to handle the case where a symbol-only line is the last line in a section.
    addr_t end = 0;
    for (const auto &line : ir) {
      if (line->type() == static_cast<int>(MachineIR::Type::Symbol)) {
        auto *as_symbol = static_cast<SymbolLine *>(line);
        const bool targeted = as_symbol->target && ret.count(as_symbol->target) != 0;
        // A label at the end of its section has size 0.
        Location location{.section = section, .address = end, .size = 0, .is_code = false};
        if (targeted) {
          const auto &t = ret.at(as_symbol->target);
          location = {.section = section, .address = t.address, .size = t.size, .is_code = is_code(*as_symbol->target)};
        }
        symbol_lines.emplace_back(line, Address(location.address, 0, desc.section_index));
        as_symbol->symbol.entry->value = location;
      }
      // Not a symbol line; update the end address
      else if (ret.count(line) != 0) {
        const auto &placed = ret.at(line);
        end = placed.address + placed.size;
      }
    }
  }
  ret.container.insert(ret.container.end(), symbol_lines.begin(), symbol_lines.end());
  std::ranges::sort(ret.container, {}, &IRMemoryAddressPair<Address>::first);
  return ret;
}

struct Relocation {
  SymbolOffset target; // S + A
  u32 section_offset;  // Offset into a section's object code (in bytes) of the field which needs relocation.
  u32 type;            // Architecture specific, e.g., RelocationsPep.
};

// True if the operand depends on a symbol which can move (e.g., a label or undefined symbol) or it uses a relocation
// function (%pcrel).
bool value_needs_relocation(const Operand &operand, const pepp::core::symbol::SymbolTable &symtab);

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
  // The tree's first symbols in postfix order, or nullptr. The symbol table owns the entries.
  std::array<const pepp::core::symbol::Entry *, 2> symbols{};
  i64 addend = 0; // The tree's constant, sign-extended.

  // Return true if the tree
  // A lone symbol is treated as expr::Kind::Identifier.
  bool matches(const OperandPattern &pattern) const;
  // Must have matched a pattern which holds a symbol.
  SymbolOffset target() const { return SymbolOffset{symbols[0], addend}; }
};
// Returns nullopt if the operand is neither a symbol nor an expression.
std::optional<SimplifiedOperand> simplify_operand(const Operand &operand,
                                                  const pepp::core::symbol::SymbolTable &symtab);
// The operand as `symbol [+ constant]` where symbol may be a constant.
std::optional<SymbolOffset> symbol_offset(const Operand &operand, const pepp::core::symbol::SymbolTable &symtab);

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

// Report a diagnostic and return false if the operand cannot be encoded under the constraint. If narrowing_relocation
// is set, a symbol too large for the field passes, since it needs a relocation.
bool validate_argument(DiagnosticTable &diag, const MachineIR &line, const Operand &operand,
                       const pepp::core::symbol::SymbolTable &symtab, ArgumentConstraint constraint, u8 address_bits,
                       bool narrowing_relocation = false);
// As above, for a value computed while generating object code (e.g., a branch's offset to its target).
bool validate_value(DiagnosticTable &diag, const MachineIR &line, expr::Value value, ArgumentConstraint constraint);

// Must follow assign_addresses(), since .SIZE may subtract addresses.
void assign_symbol_sizes(DiagnosticTable &diag, std::span<MachineIR *const> lines,
                         const pepp::core::symbol::SymbolTable &symtab);

struct ProgramObjectCodeResult {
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
using LinesByAddress = fc::vector_map<u32, const MachineIR *>;

// Reports values too wide for their field and leaves zeros. Returns an empty result if the total size is too large.
template <typename Address, typename Visitor, typename... Extra>
ProgramObjectCodeResult to_object_code(DiagnosticTable &diag, const IRMemoryAddressTable<Address> &addresses,
                                       std::vector<Section> &prog, const Extra &...extra) {
  ProgramObjectCodeResult ret;
  if (!detail::check_total_size<Address>(diag, prog)) return ret;
  std::vector<detail::SectionOffsets> offsets(prog.size(), detail::SectionOffsets{});
  u64 total_object_code_size = 0;
  for (u32 it = 0; it < prog.size(); it++) {
    const auto &sec = prog[it];
    if (sec.descriptor.flags.z) continue; // No bytes in ELF for Z section; no relocations possible.
    offsets[it].object_code_size = sec.descriptor.byte_count;
    offsets[it].object_code_offset = total_object_code_size;
    total_object_code_size += sec.descriptor.byte_count;
  }
  ret.object_code = std::make_shared<pepp::bts::BlockStorage>();
  ret.object_code->allocate(total_object_code_size);
  ret.section_slices.reserve(prog.size());
  ret.relocations.resize(prog.size());

  for (u32 it = 0; it < prog.size(); it++) {
    const auto &[sec, ir] = prog[it];
    const auto &offset = offsets[it];
    auto &slice = ret.section_slices.emplace_back(ret.object_code, offset.object_code_offset, offset.object_code_size);
    if (sec.flags.z) continue;
    LinesByAddress lines_by_address;
    for (const auto &line : ir)
      if (const auto found = addresses.find(line); found != addresses.end() && found->second.size > 0)
        lines_by_address.container.emplace_back(found->second.address, line);
    // Establish flat-map invariant
    std::sort(lines_by_address.container.begin(), lines_by_address.container.end());
    Visitor visitor(diag, addresses, lines_by_address, sec, slice.get(0, slice.size()), ret.relocations[it], extra...);
    for (const auto &line : ir) visitor.accept(line);
  }
  return ret;
}
} // namespace pepp::tc::asmb
