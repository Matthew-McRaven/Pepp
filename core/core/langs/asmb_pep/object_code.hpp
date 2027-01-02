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
#include <optional>
#include <span>
#include "core/compile/ir_machine/line/macro.hpp"
#include "core/integers.h"
#include "core/langs/asmb/elf_output.hpp"
#include "core/langs/asmb/ir_constraints.hpp"
#include "core/langs/asmb/ir_program.hpp"
#include "core/langs/asmb/listing.hpp"
#include "core/langs/asmb/mmio.hpp"
#include "ir_attributes.hpp"

namespace pepp::core::symbol {
class SymbolTable;
}
namespace pepp::tc {
class DiagnosticTable;
} // namespace pepp::tc

namespace pepp::tc::asmb_pep {

inline const asmb::SectionDescriptor text_section = {.name = ".text", .flags = {.r = true, .w = true, .x = true}};

struct SectionAnalysisResults {
  std::vector<asmb::Section> sections;
  std::vector<std::string> system_calls;
  std::vector<asmb::IO> mmios;
};

// Groups the lines by section, lists the system calls and ports, and hides the object code before the first .BURN.
SectionAnalysisResults split_to_sections(DiagnosticTable &diag, std::span<MachineIR *const> prog,
                                         asmb::SectionDescriptor initial_section = text_section);

// Lay out sections using assign_addresses.
asmb::IRMemoryAddressTable<Address> assign_addresses(DiagnosticTable &diag, std::vector<asmb::Section> &prog);

// The constraint for a line's argument.
std::optional<asmb::ArgumentConstraint> argument_constraint(const MachineIR &line);

// Leaves a relocation for each undefined symbol.
asmb::ProgramObjectCodeResult to_object_code(DiagnosticTable &diag, const asmb::IRMemoryAddressTable<Address> &,
                                             std::vector<asmb::Section> &prog,
                                             const pepp::core::symbol::SymbolTable &symtab);

// Writes one listing line program per listing.
asmb::ElfResult to_elf(std::vector<asmb::Section> &prog, const asmb::IRMemoryAddressTable<Address> &addrs,
                       const asmb::ProgramObjectCodeResult &object_code, const pepp::core::symbol::SymbolTable &symbols,
                       const std::vector<asmb::IO> &mmios, const asmb::DebugLineFiles &files = {},
                       const std::vector<const InlineMacroDefinition *> &macros = {},
                       pepp::bts::ElfMachineType machine = pepp::bts::ElfMachineType::EM_PEP10,
                       bits::span<const asmb::Listing> listings = {});
} // namespace pepp::tc::asmb_pep
