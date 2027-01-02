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
#include "core/langs/asmb/debug/info.hpp"
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>
#include "core/compile/ir_machine/line/macro.hpp"
#include "core/formats/dwarf/die_tree_output.hpp"
#include "core/formats/dwarf/rnglists.hpp"
#include "core/langs/asmb/debug/frame.hpp"
#include "core/langs/asmb/debug/info_tree.hpp"
#include "core/langs/asmb/debug/macro.hpp"
#include "core/langs/asmb/debug/sized_function.hpp"

namespace {
constexpr auto debugProducer = "Pepp";
constexpr u64 assembler_language = bits::to_underlying(pepp::bts::Languages::DW_LANG_Assembler);

// Appends one range per non-empty section to .debug_rnglists, and returns the new list's offset.
template <pepp::bts::ElfBits B, pepp::bts::ElfEndian E>
size_t write_range_list(pepp::bts::DwarfOutput<B, E> &out, const std::vector<pepp::tc::asmb::Section> &prog) {
  pepp::bts::RangeListWriter<E> ranges(out.rnglists.data, out.address_size);
  const auto list = ranges.list_offset();
  for (const auto &[desc, lines] : prog) {
    // A NOBITS section has no data, so compute its size from its addresses.
    const u64 size = desc.flags.z ? desc.byte_count : out.file.section_data[desc.section_index]->size();
    if (size == 0) continue;
    out.rnglists.relocations.push_back({ranges.start_length(0, size), desc.section_index, 0, out.address_relocation});
  }
  ranges.end_list();
  ranges.finish();
  return list;
}

void append_unit_strings(pepp::bts::DebugInfoTree &tree, std::string_view name, std::string_view directory) {
  using enum pepp::bts::AttributeNames;
  using enum pepp::bts::AttributeForms;
  tree.append_attribute(tree.root(), DW_AT_name, DW_FORM_string, std::string(name));
  tree.append_attribute(tree.root(), DW_AT_comp_dir, DW_FORM_string, std::string(directory));
  tree.append_attribute(tree.root(), DW_AT_producer, DW_FORM_string, std::string(debugProducer));
}
} // namespace

std::vector<pepp::bts::LineRow>
pepp::tc::asmb::write_debug_info(pepp::bts::AnyGrowableElf &elf, u8 address_size, u32 address_relocation,
                                 u32 offset_relocation, const std::vector<Section> &prog, const AddressTable &addrs,
                                 const pepp::core::symbol::SymbolTable &table, bits::span<const Listing> listings,
                                 const DebugLineFiles &files,
                                 const std::vector<const InlineMacroDefinition *> &macros) {
  const auto source_name = source_unit_name(files);
  const auto directory = detail::name_or(files.directory, ".");
  // Map every row, symbol, entry and macro before writing the source's line program, whose header lists the files.
  DebugFileTable file_table(files);
  auto rows = detail::source_line_rows(prog, addrs, files, file_table);
  if (!files.debug_info) return rows;
  const auto assembly_rows = detail::assembly_line_rows(prog, addrs, files, rows);
  std::vector<detail::SizedFunction> functions;
  if (files.context) functions = detail::sized_functions(files.context->lines(), addrs);
  auto tree = files.entries ? detail::resolve_values(*files.entries, table, functions, file_table)
                            : detail::symbol_tree(prog, table, file_table);
  for (const auto *macro : macros) file_table.coordinates(macro->location);
  auto f = [&](auto &file) {
    if (!file) return;
    pepp::bts::DwarfOutput out(*file, address_size, address_relocation, offset_relocation, directory);
    const auto line_program = write_line_program(out, source_name, file_table.names().subspan(1), rows);
    const auto range_list = write_range_list(out, prog);
    using enum pepp::bts::AttributeNames;
    using enum pepp::bts::AttributeForms;
    const auto root = tree.root();
    const bool is_assembly = !files.entries;
    // Section 3.1.1. Assembly units follow the attribute order of GNU as.
    tree.append_attribute(root, DW_AT_stmt_list, DW_FORM_sec_offset,
                          pepp::bts::SectionOffset{out.line.name, line_program});
    tree.append_attribute(root, DW_AT_ranges, DW_FORM_sec_offset,
                          pepp::bts::SectionOffset{out.rnglists.name, range_list});
    if (is_assembly) {
      const auto macro_offset = write_macro_unit(out, line_program, file_table, macros);
      tree.append_attribute(root, DW_AT_macros, DW_FORM_sec_offset,
                            pepp::bts::SectionOffset{out.macro.name, macro_offset});
    }
    append_unit_strings(tree, source_name, out.directory);
    // A compiler's tree already has DW_AT_language.
    if (is_assembly) tree.append_attribute(root, DW_AT_language, DW_FORM_data2, assembler_language);
    pepp::bts::write_compile_unit(out, std::move(tree));
    const auto write_lines = [&](std::string_view name, bits::span<const pepp::bts::LineRow> line_table) {
      // Address lookups select a unit by DW_AT_ranges, so only the source's unit has one.
      pepp::bts::DebugInfoTree unit;
      const auto offset = write_line_program(out, name, {}, line_table);
      unit.append_attribute(unit.root(), DW_AT_stmt_list, DW_FORM_sec_offset,
                            pepp::bts::SectionOffset{out.line.name, offset});
      append_unit_strings(unit, name, out.directory);
      unit.append_attribute(unit.root(), DW_AT_language, DW_FORM_data2, assembler_language);
      pepp::bts::write_compile_unit(out, std::move(unit));
    };
    // Must follow the source's unit, since LLDB and addr2line report the first unit covering an address.
    if (!assembly_rows.empty()) write_lines(assembly_file(files), assembly_rows);
    for (const auto &listing : listings) write_lines(listing.file, listing.rows);
    if (files.cie) write_call_frames(out, *files.cie, functions, addrs);
    out.relocate();
  };
  std::visit(f, elf);
  return rows;
}
