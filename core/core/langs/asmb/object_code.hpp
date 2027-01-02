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

#include <memory>
#include <span>
#include <string_view>
#include <vector>
#include "core/compile/diagnostic/diagnostic_table.hpp"
#include "core/compile/ir_machine/operand.hpp"
#include "core/compile/symbol/symbol_table.hpp"
#include "core/formats/elf/packed_storage.hpp"
#include "core/langs/asmb/ir_constraints.hpp"
#include "core/langs/asmb/ir_program.hpp"
#include "core/langs/expr/value.hpp"

namespace pepp::tc::asmb {
namespace detail {
struct SectionOffsets {
  size_t object_code_offset = 0, object_code_size = 0;
};

// Returns true if the total section size fits the address space and sh_size, otherwise reports a fatal error.
bool check_total_size(DiagnosticTable &diag, const std::vector<Section> &prog, u64 address_space);
} // namespace detail

// Hides the line's object code from listings.
void suppress_object_code(MachineIR &line);

// Groups the lines by section, keeping program order. Changed flags are fatal except for a special section.
std::vector<Section> split_to_sections(
    DiagnosticTable &diag, std::span<MachineIR *const> prog, const SectionDescriptor &initial_section,
    bool (*is_special_section)(std::string_view name) = [](std::string_view) { return false; });

// Assign each line its offset into its section. If the size of a line changes, call this again.
AddressTable assign_addresses(DiagnosticTable &diag, std::vector<Section> &prog, u64 address_space,
                              bool (*is_code)(const MachineIR &));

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
  // Indexed by a section's position in the program.
  std::vector<std::vector<Relocation>> relocations;
  // Backs every slice in section_slices.
  std::shared_ptr<pepp::bts::BlockStorage> object_code;
  // Indexed by a section's position in the program. A Z section has an empty slice.
  std::vector<pepp::bts::BlockStorage::BlockStorageSlice> section_slices;
};

// Reports values too wide for their field and leaves zeros. Returns an empty result if the total size is too large.
template <typename Visitor>
ProgramObjectCodeResult to_object_code(DiagnosticTable &diag, const AddressTable &addresses, std::vector<Section> &prog,
                                       const pepp::core::symbol::SymbolTable &symtab, u64 address_space) {
  ProgramObjectCodeResult ret;
  if (!detail::check_total_size(diag, prog, address_space)) return ret;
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
