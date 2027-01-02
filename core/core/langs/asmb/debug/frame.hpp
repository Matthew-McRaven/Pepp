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
#include "core/compile/symbol/entry.hpp"
#include "core/formats/dwarf/call_frame.hpp"
#include "core/formats/dwarf/sections.hpp"
#include "core/integers.h"
#include "core/langs/asmb/debug/sized_function.hpp"
#include "core/langs/asmb/ir_program.hpp"
#include "core/langs/asmb/object/elf_symbol.hpp"
#include "core/math/bitmanip/span.hpp"

namespace pepp::tc::asmb {
// Write a CIE and an FDE per function, with a row at each change of MachineIR::cfa_offset (Section 6.4).
template <pepp::bts::ElfBits B, pepp::bts::ElfEndian E>
void write_call_frames(pepp::bts::DwarfOutput<B, E> &out, const pepp::bts::CommonInformationEntry &cie,
                       bits::span<const detail::SizedFunction> functions, const AddressTable &addrs) {
  using enum pepp::bts::CallFrameOpcodes;
  using Writer = pepp::bts::CallFrameEntryWriter<E>;
  auto &frame = out.frame.value();
  const auto cie_offset = Writer(frame.data, cie).offset();
  for (const auto &function : functions) {
    const auto *symbol = function.symbol;
    const u64 start = numeric_value(*symbol);
    Writer entry(frame.data, cie,
                 {.cie_pointer = cie_offset, .initial_location = start, .address_range = function.size});
    frame.relocations.push_back({.offset = entry.cie_pointer_field(),
                                 .section = frame.index,
                                 .addend = cie_offset,
                                 .type = out.target.offset_relocation});
    frame.relocations.push_back({.offset = entry.initial_location_field(),
                                 .section = elf_section_of(*symbol),
                                 .addend = start,
                                 .type = out.target.address_relocation});
    u64 row = start;
    // The CIE already gives the first instruction its CFA offset.
    std::optional<u16> cfa_offset;
    for (auto *line : function.lines) {
      if (line->cfa_offset == 0) continue;
      else if (cfa_offset && line->cfa_offset != *cfa_offset) {
        const u64 address = addrs.at(line).address;
        entry.append_advance_loc(address - row);
        entry.append({.opcode = DW_CFA_def_cfa_offset, .operands = {line->cfa_offset}});
        row = address;
      }
      cfa_offset = line->cfa_offset;
    }
  }
}
} // namespace pepp::tc::asmb
