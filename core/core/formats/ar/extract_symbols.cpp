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

#include "core/formats/ar/extract_symbols.hpp"
#include <ranges>
#include <variant>
#include "core/formats/elf/packed_access_symbol.hpp"

namespace pepp::bts {

namespace {
// Returns the names of the undefined or defined global symbols, omitting files and sections.
template <ElfBits B, ElfEndian E> std::vector<std::string_view> globals(const PackedElf<B, E> &elf, bool undefined) {
  std::vector<std::string_view> ret;
  for (u16 sec = 0; sec < elf.section_headers.size(); ++sec) {
    const auto &shdr = elf.section_headers[sec];
    if (shdr.sh_type != bits::to_underlying(SectionTypes::SHT_SYMTAB)) continue;
    // An out-of-range sh_link has no string table to read.
    else if (shdr.sh_link >= elf.section_headers.size()) break;
    const PackedSymbolReader<B, E> symtab(elf, sec);
    for (const auto sym : symtab | std::views::drop(1)) {
      if (sym.st_bind() == SymbolBinding::STB_LOCAL || sym.is_undef() != undefined) continue;
      else if (sym.st_type() == SymbolType::STT_FILE || sym.st_type() == SymbolType::STT_SECTION) continue;
      const auto name = symtab.get_symbol_name(sym);
      ret.emplace_back(name.data(), name.size());
    }
    // An object file has at most one SHT_SYMTAB.
    break;
  }
  return ret;
}
} // namespace

std::vector<std::string_view> defined_globals(const AnyInputElf &elf) {
  return std::visit([](const auto &file) { return globals(*file, /*undefined=*/false); }, elf);
}

std::vector<std::string_view> undefined_globals(const AnyInputElf &elf) {
  return std::visit([](const auto &file) { return globals(*file, /*undefined=*/true); }, elf);
}

} // namespace pepp::bts
