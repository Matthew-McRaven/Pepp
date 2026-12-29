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
#include <core/compile/symbol/entry.hpp>
#include <map>
#include <span>
#include <zpp_bits.h>
#include "core/compile/ir_machine/attr_section.hpp"
#include "core/compile/ir_machine/line_macro.hpp"
#include "core/integers.h"
#include "core/langs/asmb/elf_output.hpp"
#include "core/langs/asmb/ir_constraints.hpp"
#include "core/langs/asmb/ir_program.hpp"
#include "core/langs/asmb/listing.hpp"
#include "core/math/bitmanip/leb128.hpp"
#include "fmt/format.h"
#include "ir_attributes.hpp"

namespace pepp::core::symbol {
class LeafTable;
}
namespace pepp::tc {
class DiagnosticTable;
} // namespace pepp::tc

namespace pepp::tc::asmb_riscv {

struct SectionAnalysisResults {
  std::vector<std::pair<asmb::SectionDescriptor, std::vector<MachineIR *>>> grouped_ir;
};

// The returned vector points to the same underlying IR as the (linear) input program.
// This allows addresses to be propogated to input original. which is useful for generating the listing.
//
// Also extracts system-calls and memory-mapped IO declarations since this is the one time we iterate overthe whole IR
// at once.
SectionAnalysisResults split_to_sections(DiagnosticTable &diag, std::span<MachineIR *const> prog,
                                         asmb::SectionDescriptor initial_section = asmb::default_descriptor);

// Lay out sections using assign_addresses.
asmb::IRMemoryAddressTable<Address>
assign_addresses(DiagnosticTable &diag, std::vector<std::pair<asmb::SectionDescriptor, std::vector<MachineIR *>>> &prog,
                 const pepp::core::symbol::LeafTable &symtab);

// The constraint for a line's argument.
std::optional<asmb::ArgumentConstraint> argument_constraint(const MachineIR &line);

asmb::ProgramObjectCodeResult
to_object_code(DiagnosticTable &diag, const asmb::IRMemoryAddressTable<Address> &,
               std::vector<std::pair<asmb::SectionDescriptor, std::vector<MachineIR *>>> &prog,
               const pepp::core::symbol::LeafTable &symtab);

// The listing line program is written only if `listing` is non-null.
asmb::ElfResult to_elf(std::vector<std::pair<asmb::SectionDescriptor, std::vector<MachineIR *>>> &prog,
                       const asmb::IRMemoryAddressTable<Address> &addrs,
                       const asmb::ProgramObjectCodeResult &object_code, const pepp::core::symbol::LeafTable &symbols,
                       const asmb::DebugLineFiles &files = {},
                       const std::vector<const InlineMacroDefinition *> &macros = {},
                       bits::span<const asmb::Listing> listings = {});

} // namespace pepp::tc::asmb_riscv
