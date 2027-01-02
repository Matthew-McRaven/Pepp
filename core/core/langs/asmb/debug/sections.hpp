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
#include <array>
#include <optional>
#include <ranges>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>
#include "core/formats/elf/enums_sections.hpp"
#include "core/formats/elf/packed_access_relocations.hpp"
#include "core/formats/elf/packed_access_symbol.hpp"
#include "core/formats/elf/packed_elf.hpp"
#include "core/formats/elf/packed_ops.hpp"
#include "core/integers.h"

namespace pepp::tc::asmb {

static inline const auto debugAbbrevSection = ".debug_abbrev";
static inline const auto debugInfoSection = ".debug_info";
static inline const auto debugLineSection = ".debug_line";
static inline const auto debugMacroSection = ".debug_macro";
static inline const auto debugRnglistsSection = ".debug_rnglists";
// The sections required by write_debug_info(). Only assembly source fills .debug_macro.
static inline const std::array<const char *, 5> debugSections{debugAbbrevSection, debugInfoSection, debugLineSection,
                                                               debugRnglistsSection, debugMacroSection};
// The call frame information of compiled functions. Assembly source gets no such section.
static inline const auto debugFrameSection = ".debug_frame";
// The producer named by DW_AT_producer.
static inline const auto debugProducer = "Pepp";

namespace detail {
// An address or offset at `offset` in a DWARF section, relocated against the STT_SECTION symbol of `section`.
struct SectionRelocation {
  size_t offset;
  u16 section;
  u64 addend;
  // The machine's relocation type (e.g., R_RISCV_32).
  u32 type;
};

struct DwarfSection {
  const char *name;
  u16 index;
  pepp::bts::AStorage &data;
  // Written to .rela<name> by DwarfOutput::relocate.
  std::vector<SectionRelocation> relocations;
};

// Writes .rela<name of target>, relocating each entry against its requested section's symbol.
template <pepp::bts::ElfBits B, pepp::bts::ElfEndian E>
void write_section_relocations(pepp::bts::PackedGrowableElfFile<B, E> &elf, u16 rel_target_shndx, std::string_view name,
                               const std::vector<SectionRelocation> &relocations) {
  using namespace pepp::bts;
  if (relocations.empty()) return;
  u16 symtab = 0;
  for (u16 it = 1; it < elf.section_headers.size() && symtab == 0; ++it)
    if (elf.section_headers[it].sh_type == bits::to_underlying(SectionTypes::SHT_SYMTAB)) symtab = it;
  if (symtab == 0) throw std::logic_error("write_section_relocations: no .symtab to relocate against");
  // Collect the symbols before adding a section, since the reader holds references into the section headers.
  std::vector<u32> section_symbol(elf.section_headers.size(), 0);
  {
    PackedSymbolReader<B, E> reader(elf, symtab);
    const auto symbols = reader | std::views::drop(1);
    for (auto it = symbols.begin(); it != symbols.end(); ++it)
      if (const auto symbol = *it; symbol.st_type() == SymbolType::STT_SECTION)
        section_symbol.at(symbol.st_shndx) = static_cast<u32>(it.index());
  }
  const auto rela = add_named_rela(elf, ".rela" + std::string(name), symtab, rel_target_shndx);
  elf.section_headers[rela].sh_flags = bits::to_underlying(pepp::bts::SectionFlags::SHF_INFO_LINK);
  elf.section_headers[rela].sh_addralign = sizeof(word<B>);
  PackedRelocationWriter<B, E> writer(elf, rela);
  for (const auto &[offset, section, addend, type] : relocations) {
    const u32 symbol = section_symbol.at(section);
    if (symbol == 0) throw std::logic_error("write_section_relocations: section has no STT_SECTION symbol");
    writer.add_rela(offset, type, symbol, static_cast<sword<B>>(addend));
  }
}
} // namespace detail

// The ELF file and DWARF sections written by write_debug_info.
template <pepp::bts::ElfBits B, pepp::bts::ElfEndian E> struct DwarfOutput {
  // Throws if sections_to_elf did not reserve every section in debugSections.
  DwarfOutput(pepp::bts::PackedGrowableElfFile<B, E> &file, u8 address_size, u32 address_relocation,
              u32 offset_relocation, std::string_view directory)
      : file(file), address_size(address_size), address_relocation(address_relocation),
        offset_relocation(offset_relocation), directory(directory), abbrev(reserved(debugAbbrevSection)),
        info(reserved(debugInfoSection)), line(reserved(debugLineSection)), rnglists(reserved(debugRnglistsSection)),
        macro(reserved(debugMacroSection)) {
    if (pepp::bts::find_named_section(file, debugFrameSection) != 0) frame.emplace(reserved(debugFrameSection));
  }

  // Write the .rela section of each DWARF section that has relocations.
  void relocate() {
    for (const auto *section : {&line, &rnglists, &info, &macro, frame ? &*frame : nullptr})
      if (section) detail::write_section_relocations<B, E>(file, section->index, section->name, section->relocations);
  }

  pepp::bts::PackedGrowableElfFile<B, E> &file;
  u8 address_size;
  // The machine's relocation types for address fields and section-offset fields.
  u32 address_relocation, offset_relocation;
  // DW_AT_comp_dir, and the directory of every line program.
  std::string_view directory;
  detail::DwarfSection abbrev, info, line, rnglists, macro;
  // Set only if sections_to_elf() reserved debugFrameSection.
  std::optional<detail::DwarfSection> frame;

private:
  detail::DwarfSection reserved(const char *name) const {
    const auto index = pepp::bts::find_named_section(file, name);
    if (index == 0) throw std::logic_error(std::string("sections_to_elf did not reserve ") + name);
    return {name, index, *file.section_data[index]};
  }
};
} // namespace pepp::tc::asmb
