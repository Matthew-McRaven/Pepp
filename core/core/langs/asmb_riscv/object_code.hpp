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
#include "core/arch/riscv/isa/rv_extensions.hpp"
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
// Returns the default flags of a gABI special section (e.g., .data or .data.x), or nullopt for any other name.
std::optional<SectionFlags> special_section_flags(std::string_view name);
bool is_thread_local_section(std::string_view name);

inline const asmb::SectionDescriptor text_section = {.name = ".text", .flags = *special_section_flags(".text")};

// Returns the lines plus .bss space for the .comm symbols made .local, and sets the values of the others.
std::vector<MachineIR *> allocate_commons(DiagnosticTable &diag, asmb::Context &ctx, std::span<MachineIR *const> prog);

struct SectionAnalysisResults {
  std::vector<std::pair<asmb::SectionDescriptor, std::vector<MachineIR *>>> grouped_ir;
};

// Groups the lines by section, keeping program order in each. The result shares the input's lines, so the addresses
// assigned to it also locate the lines of the caller's program (e.g., for a listing).
SectionAnalysisResults split_to_sections(DiagnosticTable &diag, std::span<MachineIR *const> prog,
                                         asmb::SectionDescriptor initial_section = text_section);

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

// Writes one listing line program per listing.
asmb::ElfResult to_elf(std::vector<std::pair<asmb::SectionDescriptor, std::vector<MachineIR *>>> &prog,
                       const asmb::IRMemoryAddressTable<Address> &addrs,
                       const asmb::ProgramObjectCodeResult &object_code, const pepp::core::symbol::LeafTable &symbols,
                       const asmb::DebugLineFiles &files = {},
                       const std::vector<const InlineMacroDefinition *> &macros = {},
                       bits::span<const asmb::Listing> listings = {});
// Adds .riscv.attributes from the .attribute lines. The extensions supply a missing arch attribute.
void write_attributes(asmb::ElfResult &result, std::span<MachineIR *const> prog, riscv::Extensions extensions);
// Gives each .equ alias lacking .type or .size the one from the nearest symbol along its chain.
void copy_symbol_attributes(std::span<MachineIR *const> prog);
// Writes the .ident strings, if any, to .comment.
void write_idents(asmb::ElfResult &result, std::span<MachineIR *const> prog);

} // namespace pepp::tc::asmb_riscv
