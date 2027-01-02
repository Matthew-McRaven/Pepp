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
#include <expected>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>
#include "core/compile/ir_machine/line/macro.hpp"
#include "core/compile/macro/macro_table.hpp"
#include "core/formats/dwarf/macro.hpp"
#include "core/formats/dwarf/sections.hpp"
#include "core/formats/elf/packed_elf.hpp"
#include "core/formats/elf/packed_ops.hpp"
#include "core/integers.h"
#include "core/langs/asmb/debug/line.hpp"

namespace pepp::tc::asmb {
namespace detail {
// Convert a macro definition into a well-formatted definition string per Section 6.3.2.2. A parameter with a default
// value is written as name=default, which Section 6.3.2.2 does not describe.
std::string define_string(const MacroDefinition &definition);
// The macro of a define string written by define_string.
std::expected<std::shared_ptr<MacroDefinition>, std::string> parse_define_string(std::string_view string);
} // namespace detail

// Write a macro unit into .debug_macro and return its offset. source_unit is the source's offset in .debug_line. The
// macros are written in vector order.
template <pepp::bts::ElfBits B, pepp::bts::ElfEndian E>
size_t write_macro_unit(pepp::bts::DwarfOutput<B, E> &out, size_t source_unit, DebugFileTable &file_table,
                        const std::vector<const InlineMacroDefinition *> &macros) {
  // Refer to the source unit, so that DW_MACRO_start_file names the source rather than the listing.
  pepp::bts::MacroUnitWriter<E> unit(out.macro.data, static_cast<u32>(source_unit));
  // Section 6.3.3.1: the primary source file's DW_MACRO_start_file is at line 0. debug_line_header repeats the
  // primary source file as file 1, which GCC also uses here.
  unit.start_file(0, 1);
  for (const auto &macro : macros) {
    if (!macro->macro) throw std::logic_error("write_macro_unit: .MACRO was never registered");
    const auto [file, line] = file_table.coordinates(macro->location);
    // Line 0 stands in for the unknown line of the #include (Section 6.3.3.1).
    if (file != 1) unit.start_file(0, file);
    unit.define(line, detail::define_string(*macro->macro));
    if (file != 1) unit.end_file();
  }
  unit.end_file();
  out.macro.relocations.push_back({.offset = *unit.debug_line_offset_field(),
                                   .section = out.line.index,
                                   .addend = source_unit,
                                   .type = out.target.offset_relocation});
  return unit.finish();
}

// A macro read from .debug_macro, with the 1-based source line which defined it.
struct DebugMacro {
  std::shared_ptr<MacroDefinition> definition;
  u32 line = 0;
};

// Decodes every macro unit of elf's .debug_macro, as written by write_macro_unit, in the order they were written.
// Only definitions inside a DW_MACRO_start_file are returned, since others come from outside the source (Section
// 6.3.2.4). A DW_MACRO_undef removes the earlier definitions of its name.
template <pepp::bts::ElfBits B, pepp::bts::ElfEndian E>
std::expected<std::vector<DebugMacro>, std::string> read_macros(const pepp::bts::PackedElf<B, E> &elf) {
  const auto data = pepp::bts::section_bytes(elf, pepp::bts::debugMacroSection);
  std::vector<DebugMacro> ret;
  for (const auto &unit : pepp::bts::MacroUnitReader<E>(data)) {
    if (!unit) return std::unexpected(unit.error());
    for (const auto &[opcode, line, string, in_file] : unit->entries) {
      switch (opcode) {
      case pepp::bts::MacroOpcodes::DW_MACRO_define: {
        if (!in_file) break;
        auto definition = detail::parse_define_string(string);
        if (!definition) return std::unexpected(definition.error());
        ret.push_back({std::move(*definition), static_cast<u32>(line)});
        break;
      }
      case pepp::bts::MacroOpcodes::DW_MACRO_undef:
        std::erase_if(ret, [&](const DebugMacro &macro) { return macro.definition->name == string; });
        break;
      // Do not silently fail on unexpected opcodes.
      default:
        return std::unexpected("unsupported macro information opcode " +
                               std::to_string(bits::to_underlying(opcode)));
      }
    }
  }
  return ret;
}

// Insert the macros of elf's .debug_macro into a new table with a given parent.
std::expected<std::shared_ptr<MacroTable>, std::string> read_macro_table(const pepp::bts::AnyInputElf &elf,
                                                                         std::shared_ptr<const MacroTable> parent);
} // namespace pepp::tc::asmb
