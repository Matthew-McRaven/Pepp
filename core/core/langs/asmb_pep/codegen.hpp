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
#include "core/compile/ir_linear/line_macro.hpp"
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

static const SectionDescriptor default_descriptor = {.name = ".text", .flags = SectionFlags(true, true, true, false)};
static constexpr u64 pep_address_space_size =
    u64(1) << bts::address_bits(bts::ElfMachineType::EM_PEP10, bts::ElfBits::b32);

struct PeppSectionAnalysisResults {
  std::vector<std::pair<SectionDescriptor, IRProgram>> grouped_ir;
  std::vector<std::string> system_calls;
  std::vector<IO> mmios;
};

// Expects that tree-like IR has already been flattened in a previous step.
// See pepp::tc::parser::flatten_macros.
// The returned vector points to the same underlying IR as the (linear) input program.
// This allows addresses to be propogated to input original. which is useful for generating the listing.
//
// Also extracts system-calls and memory-mapped IO declarations since this is the one time we iterate overthe whole IR
// at once.
PeppSectionAnalysisResults pepp_split_to_sections(DiagnosticTable &diag, IRProgram &prog,
                                                  const pepp::core::symbol::LeafTable &symtab,
                                                  SectionDescriptor initial_section = default_descriptor);

// Lay out sections using assign_addresses.
IRMemoryAddressTable<PeppAddress> pepp_assign_addresses(DiagnosticTable &diag,
                                                        std::vector<std::pair<SectionDescriptor, IRProgram>> &prog);

// The constraint for a line's argument.
std::optional<ArgumentConstraint> pepp_argument_constraint(const LinearIR &line);

// Object code larger than the address space is an error, and produces no object code. Undefined symbols are left as
// relocations.
ProgramObjectCodeResult pepp_to_object_code(DiagnosticTable &diag, const IRMemoryAddressTable<PeppAddress> &,
                                            std::vector<std::pair<SectionDescriptor, IRProgram>> &prog,
                                            const pepp::core::symbol::LeafTable &symtab);

// The listing line program is written only if `listing` is non-null.
ElfResult pepp_to_elf(std::vector<std::pair<SectionDescriptor, IRProgram>> &prog,
                      const IRMemoryAddressTable<PeppAddress> &addrs, const ProgramObjectCodeResult &object_code,
                      const pepp::core::symbol::LeafTable &symbols, const std::vector<IO> &mmios,
                      const DebugLineFiles &files = {},
                      const std::vector<std::shared_ptr<const InlineMacroDefinition>> &macros = {},
                      pepp::bts::ElfMachineType machine = pepp::bts::ElfMachineType::EM_PEP10,
                      bits::span<const Listing> listings = {});
} // namespace pepp::tc
