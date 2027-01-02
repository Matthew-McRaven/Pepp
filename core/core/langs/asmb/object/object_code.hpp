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

#include <optional>
#include <span>
#include <string_view>
#include <vector>
#include "core/compile/diagnostic/diagnostic_table.hpp"
#include "core/compile/ir_machine/operand.hpp"
#include "core/compile/symbol/symbol_table.hpp"
#include "core/formats/elf/packed_storage.hpp"
#include "core/langs/asmb/ir_program.hpp"
#include "core/langs/asmb/object/ir_constraints.hpp"
#include "core/langs/expr/value.hpp"

namespace pepp::tc::asmb {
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
  // Indexed by a section's position in the program. A Z section has an empty slice.
  std::vector<pepp::bts::BlockStorage::BlockStorageSlice> section_slices;
};

namespace detail {
// Returns zeroed object code for each section, or nullopt after reporting that the program is too large.
std::optional<ProgramObjectCodeResult> allocate_object_code(DiagnosticTable &diag, const std::vector<Section> &prog,
                                                            u64 address_space);
} // namespace detail

// Makes one writer with `make_writer` per section other than Z, and passes its write_line() the zeroed bytes of each
// line which occupies memory. Returns an empty result if the total size is too large.
template <typename MakeWriter>
ProgramObjectCodeResult to_object_code(DiagnosticTable &diag, const AddressTable &addresses, std::vector<Section> &prog,
                                       u64 address_space, const MakeWriter &make_writer) {
  auto ret = detail::allocate_object_code(diag, prog, address_space);
  if (!ret) return {};
  for (u32 it = 0; it < prog.size(); it++) {
    const auto &section = prog[it];
    if (section.descriptor.flags.z) continue;
    auto &slice = ret->section_slices[it];
    const auto bytes = slice.get(0, slice.size());
    auto writer = make_writer(section, ret->relocations[it]);
    for (const auto *line : section.lines) {
      const auto found = addresses.find(line);
      if (found == addresses.end() || found->second.size == 0) continue;
      const auto &range = found->second;
      writer.write_line(*line, range.address, bytes.subspan(range.address, range.size));
    }
  }
  return std::move(*ret);
}
} // namespace pepp::tc::asmb
