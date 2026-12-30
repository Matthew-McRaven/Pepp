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
#include <memory>
#include <stdexcept>
#include <vector>
#include "core/formats/elf/packed_access_strings.hpp"
#include "core/formats/elf/packed_access_symbol.hpp"
#include "core/formats/elf/packed_input_group.hpp"
#include "core/link/diagnostics.hpp"
#include "core/link/symbol_resolution.hpp"
#include "core/math/bitmanip/enums.hpp"

namespace pepp::link {

// Replace a section's data with a writable copy, since an input's bytes may be mapped read-only.
template <bts::ElfBits B, bts::ElfEndian E> void copy_section_data(bts::PackedElf<B, E> &elf, u16 index) {
  const auto bytes = bts::section_bytes(elf, index);
  elf.section_data.at(index) = std::make_shared<bts::BlockStorage>(std::vector<char>(bytes.begin(), bytes.end()));
}

// Defines each common symbol in a new COMMON section of the file owning it, after lld's replaceCommonSymbols. Reports
// a thread-local one as an error.
template <bts::ElfBits B, bts::ElfEndian E>
void replace_common_symbols(Diagnostics &diagnostics, bts::PackedInputElfGroup<B, E> &group,
                            const InputSymbols &input_symbols, const ResolvedSymbols &symbols) {
  using namespace bts;
  // Indexed by file ID. The sh_name of COMMON, or 0 before the loop copies the file's symbol and string tables.
  std::vector<u32> sh_names(group.size() + 1, 0);
  for (u32 it = 1; it < symbols.size(); ++it) {
    const auto common = symbols.common(SymbolID(it));
    if (!common) continue;
    const auto at = input_symbols.handle_of(symbols.symbol(SymbolID(it)).owner);
    auto &elf = group.file(at.file);
    const u16 symtab = input_symbols.symtab_of(at.file), shstrtab = elf.header.e_shstrndx;
    if (auto &name = sh_names[at.file.value]; name == 0) {
      copy_section_data(elf, symtab), copy_section_data(elf, shstrtab);
      name = PackedStringWriter<B, E>(elf, shstrtab).add_string("COMMON");
    }
    PackedSymbolWriter<B, E> writer(elf, symtab);
    auto symbol = writer.get_symbol(at.index);
    if (symbol.st_type() == SymbolType::STT_TLS) {
      diagnostics.add({Severity::Error, SymbolCode::TlsCommon, at});
      continue;
    }
    if (elf.section_headers.size() >= bits::to_underlying(SectionIndices::SHN_LORESERVE))
      throw std::length_error("replace_common_symbols: too many sections");
    PackedElfShdr<B, E> header;
    header.sh_name = sh_names[at.file.value];
    header.sh_type = bits::to_underlying(SectionTypes::SHT_NOBITS);
    header.sh_flags = bits::to_underlying(SectionFlags::SHF_ALLOC) | bits::to_underlying(SectionFlags::SHF_WRITE);
    header.sh_size = common->size;
    header.sh_addralign = common->alignment;
    symbol.st_shndx = static_cast<u16>(elf.section_headers.size());
    symbol.st_value = 0;
    // Replace the symbol first, since adding a section may reallocate the section tables under the writer.
    writer.replace_symbol(at.index, std::move(symbol));
    elf.section_headers.push_back(header);
    elf.section_data.push_back(std::make_shared<NullStorage>());
  }
}
} // namespace pepp::link
