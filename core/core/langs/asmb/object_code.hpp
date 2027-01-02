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
#include "core/langs/expr/value.hpp"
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

// Assigns the address to a symbol-only line and its symbol, both with size 0.
template <typename Address>
void assign_label_address(IRMemoryAddressTable<Address> &addresses, const SymbolLine &line, u16 section,
                          const SectionDescriptor &desc, typename Address::Type base_address) {
  addresses.container.emplace_back(&line, Address(base_address, 0, desc.section_index));
  line.symbol.entry->value = pepp::core::symbol::Location{.section = section, .address = base_address};
}

// Pads the section to a .ORG's target and returns the new location counter. Reports a backwards .ORG and skips it.
template <typename Address>
typename Address::Type pad_to_org(DiagnosticTable &diag, IRMemoryAddressTable<Address> &addresses,
                                  const OrgDirective &line, SectionDescriptor &desc,
                                  typename Address::Type base_address) {
  const auto target = static_cast<typename Address::Type>(immediate_value(line.argument));
  if (target < base_address) {
    const auto message =
        fmt::format("cannot move location counter backwards (from {:#x} to {:#x})", base_address, target);
    diag.add_message(line.location, message, Severity::Error);
    return base_address;
  }
  // Pad to the target, so that offsets into the section's object code equal its addresses.
  const typename Address::Type padding = target - base_address;
  if (padding > 0) addresses.container.emplace_back(&line, Address(base_address, padding, desc.section_index));
  desc.byte_count += padding;
  return target;
}

// Gives a line's location to its own label and to the labels of the symbol-only lines above it.
inline void set_label_locations(const MachineIR &line, const pepp::core::symbol::Location &location,
                                std::vector<pepp::core::symbol::Entry *> &preceding_labels) {
  for (auto *symbol : preceding_labels) symbol->value = location;
  preceding_labels.clear();
  if (const auto *declaration = line.typed_attribute<SymbolDeclaration>()) declaration->entry->value = location;
}
} // namespace detail

inline bool is_org(const MachineIR &line) {
  return line.type() == OrgDirective::TYPE && static_cast<const OrgDirective &>(line).which == OrgDirective::Which::ORG;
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
  counter->entry->value = pepp::core::symbol::Location{.section = section, .address = address};
}

// Assign each line its offset into its section. If the size of a line changes, call this again.
template <typename Address>
IRMemoryAddressTable<Address> assign_addresses(DiagnosticTable &diag, std::vector<Section> &prog,
                                               bool (*is_code)(const MachineIR &)) {
  using pepp::core::symbol::Location;
  using addr_t = typename Address::Type;
  static const auto max_address = std::numeric_limits<addr_t>::max();
  static const u64 MODULUS = static_cast<u64>(max_address) + 1;

  // Every line gets at most one entry, so the table never reallocates.
  i64 line_count = 0;
  for (const auto &[desc, ir] : prog) line_count += ir.size();
  IRMemoryAddressTable<Address> ret;
  ret.container.reserve(line_count);

  for (u16 section = 0; section < prog.size(); ++section) {
    auto &[sec_desc, ir] = prog[section];
    addr_t base_address = 0;
    sec_desc.byte_count = 0;
    // Labels which take the location of the next line with a size, unless a .ORG comes first.
    std::vector<pepp::core::symbol::Entry *> preceding_labels;
    for (const auto *line : ir) {
      using Type = MachineIR::Type;
      switch (line->type()) {
      case (int)Type::Symbol: {
        const auto &label = static_cast<const SymbolLine &>(*line);
        detail::assign_label_address(ret, label, section, sec_desc, base_address);
        preceding_labels.push_back(label.symbol.entry);
        continue;
      }
      case (int)Type::OrgDirective: {
        if (!is_org(*line)) break;
        preceding_labels.clear();
        const auto &org = static_cast<const OrgDirective &>(*line);
        base_address = detail::pad_to_org(diag, ret, org, sec_desc, base_address);
        continue;
      }
      // Give the "." in ".-f" the byte_count, since base_address wraps to 0 at the end of a full Pep section.
      case (int)Type::SizeDirective: assign_location_counter(*line, section, sec_desc.byte_count); continue;
      // The parser sets an equate's value, so assign only its location counter.
      case (int)Type::EquateDirective: assign_location_counter(*line, section, base_address); continue;
      default: break;
      }

      const auto size = line->object_code_size(base_address);
      if (!size) continue;
      ret.container.emplace_back(line, Address(base_address, *size, sec_desc.section_index));
      assign_location_counter(*line, section, base_address);
      const Location location{
          .section = section, .address = base_address, .size = static_cast<u32>(*size), .is_code = is_code(*line)};
      detail::set_label_locations(*line, location, preceding_labels);
      base_address = (base_address + *size) % MODULUS;
      sec_desc.byte_count += *size;
    }
  }

  // The table is keyed by the line pointer, so lookups work only after this sort.
  std::ranges::sort(ret.container, {}, &IRMemoryAddressPair<Address>::first);
  return ret;
}

struct Relocation {
  SymbolOffset target; // S + A
  u32 section_offset;  // Offset into a section's object code (in bytes) of the field which needs relocation.
  u32 type;            // Architecture specific, e.g., RelocationsPep.
};

// Returns false after reporting a value which violates the constraint.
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

// Reports values too wide for their field and leaves zeros. Returns an empty result if the total size is too large.
template <typename Address, typename Visitor>
ProgramObjectCodeResult to_object_code(DiagnosticTable &diag, const IRMemoryAddressTable<Address> &addresses,
                                       std::vector<Section> &prog, const pepp::core::symbol::SymbolTable &symtab) {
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
    Visitor visitor(diag, addresses, prog[it], slice.get(0, slice.size()), ret.relocations[it], symtab);
    for (const auto &line : ir) visitor.accept(line);
  }
  return ret;
}
} // namespace pepp::tc::asmb
