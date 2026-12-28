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

#pragma once
#include "core/compile/ir_machine/line_macro.hpp"
#include "core/integers.h"
#include "core/langs/asmb/elf_output.hpp"
#include "core/langs/asmb/ir_constraints.hpp"
#include "core/langs/asmb/ir_program.hpp"
#include "core/langs/asmb/listing.hpp"
#include "core/langs/asmb/mmio.hpp"
#include "ir_attributes.hpp"

namespace pepp::core::symbol {
class LeafTable;
}
namespace pepp::tc {
class DiagnosticTable;
} // namespace pepp::tc

namespace pepp::tc::asmb_pep {

static constexpr u64 address_space_size = u64(1) << bts::address_bits(bts::ElfMachineType::EM_PEP10, bts::ElfBits::b32);

struct SectionAnalysisResults {
  std::vector<std::pair<asmb::SectionDescriptor, std::vector<MachineIR *>>> grouped_ir;
  std::vector<std::string> system_calls;
  std::vector<asmb::IO> mmios;
};

// Expects that tree-like IR has already been flattened in a previous step.
// See pepp::tc::asmb::flatten_macros and flatten_functions.
// The returned vector points to the same underlying IR as the (linear) input program.
// This allows addresses to be propogated to input original. which is useful for generating the listing.
//
// Also extracts system-calls and memory-mapped IO declarations since this is the one time we iterate overthe whole IR
// at once.
SectionAnalysisResults split_to_sections(DiagnosticTable &diag, std::vector<MachineIR *> &prog,
                                         const pepp::core::symbol::LeafTable &symtab,
                                         asmb::SectionDescriptor initial_section = asmb::default_descriptor);

// Lay out sections using assign_addresses.
asmb::IRMemoryAddressTable<Address>
assign_addresses(DiagnosticTable &diag,
                 std::vector<std::pair<asmb::SectionDescriptor, std::vector<MachineIR *>>> &prog);

// The constraint for a line's argument.
std::optional<asmb::ArgumentConstraint> argument_constraint(const MachineIR &line);

// Object code larger than the address space is an error, and produces no object code. Undefined symbols are left as
// relocations.
asmb::ProgramObjectCodeResult
to_object_code(DiagnosticTable &diag, const asmb::IRMemoryAddressTable<Address> &,
               std::vector<std::pair<asmb::SectionDescriptor, std::vector<MachineIR *>>> &prog,
               const pepp::core::symbol::LeafTable &symtab);

// The listing line program is written only if `listing` is non-null.
asmb::ElfResult to_elf(std::vector<std::pair<asmb::SectionDescriptor, std::vector<MachineIR *>>> &prog,
                       const asmb::IRMemoryAddressTable<Address> &addrs,
                       const asmb::ProgramObjectCodeResult &object_code, const pepp::core::symbol::LeafTable &symbols,
                       const std::vector<asmb::IO> &mmios, const asmb::DebugLineFiles &files = {},
                       const std::vector<const InlineMacroDefinition *> &macros = {},
                       pepp::bts::ElfMachineType machine = pepp::bts::ElfMachineType::EM_PEP10,
                       bits::span<const asmb::Listing> listings = {});
} // namespace pepp::tc::asmb_pep
