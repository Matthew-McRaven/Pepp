/*
 * Copyright (c) 2023 J. Stanley Warford, Matthew McRaven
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

#include "./mmio.hpp"
#include <cstring>
#include <spdlog/spdlog.h>
#include "core/integers.h"
const ELFIO::section *obj::getMMIONoteSection(const ELFIO::elfio &elf) {
  for (auto &sec : elf.sections)
    if (sec->get_type() == ELFIO::SHT_NOTE) return &*sec;
  return nullptr;
}

ELFIO::section *obj::addMMIONoteSection(ELFIO::elfio &elf) {
  // Only create note sec & segment if they do not already exist.
  ELFIO::section *noteSec = nullptr;
  for (auto &sec : elf.sections) {
    if (sec->get_type() == ELFIO::SHT_NOTE) noteSec = &*sec;
  }
  if (noteSec == nullptr) {
    noteSec = elf.sections.add(".mmio");
    noteSec->set_type(ELFIO::SHT_NOTE);
  }

  return noteSec;
}

void addNoteSeg(ELFIO::elfio &elf) {
  auto noteSec = obj::addMMIONoteSection(elf);
  ELFIO::segment *noteSeg = nullptr;
  for (auto &seg : elf.segments) {
    if (seg->get_type() == ELFIO::PT_NOTE) noteSeg = &*seg;
  }
  if (noteSeg == nullptr) {
    noteSeg = elf.segments.add();
    noteSeg->set_type(ELFIO::PT_NOTE);
    noteSeg->add_section(noteSec, 1);
  }
}

void obj::addMMIODeclarations(ELFIO::elfio &elf, ELFIO::section *symTab, std::vector<IO> mmios) {
  SPDLOG_INFO("Creating MMIO declarations");
  ELFIO::symbol_section_accessor symTabAc(elf, symTab);
  auto noteSec = addMMIONoteSection(elf);
  addNoteSeg(elf);
  auto noteAc = ELFIO::note_section_accessor(elf, noteSec);
  // Iterate over the symtab first, since it is much longer than MMIO list
  for (ELFIO::Elf_Xword it = 1; it < symTabAc.get_symbols_num(); it++) {
    std::string name;
    ELFIO::Elf64_Addr value;
    ELFIO::Elf_Xword size;
    unsigned char bind, type, other;
    ELFIO::Elf_Half index;
    // Skip to next iteration if it does not name a valid symbol
    if (!symTabAc.get_symbol(it, name, value, size, bind, type, index, other)) continue;

    // Search the MMIO list for a matching entry, skip to next iteration if no match.
    auto target = std::find_if(mmios.cbegin(), mmios.cend(), [&name](const ::obj::IO &io) { return io.name == name; });
    if (target == mmios.cend()) continue;

    // The descriptor is the NUL-terminated symbol name, which survives linking.
    const auto descSize = static_cast<ELFIO::Elf_Word>(name.size() + 1);
    switch (target->type) {
    case ::obj::IO::Type::kInput: noteAc.add_note(0x11, "pepp.mmios", name.c_str(), descSize); break;
    case ::obj::IO::Type::kOutput: noteAc.add_note(0x12, "pepp.mmios", name.c_str(), descSize); break;
    case ::obj::IO::Type::kIDE: noteAc.add_note(0x13, "pepp.mmios", name.c_str(), descSize); break;
    }
  }
}

void obj::addIDEDeclaration(ELFIO::elfio &elf, ELFIO::section *symTab, std::string symbol) {
  ELFIO::symbol_section_accessor symTabAc(elf, symTab);
  auto noteSec = addMMIONoteSection(elf);
  addNoteSeg(elf);
  auto noteAc = ELFIO::note_section_accessor(elf, noteSec);
  // Iterate over the symtab first, since it is much longer than MMIO list
  for (ELFIO::Elf_Xword it = 1; it < symTabAc.get_symbols_num(); it++) {
    std::string name;
    ELFIO::Elf64_Addr value;
    ELFIO::Elf_Xword size;
    unsigned char bind, type, other;
    ELFIO::Elf_Half index;
    // Skip to next iteration if it does not name a valid symbol
    if (!symTabAc.get_symbol(it, name, value, size, bind, type, index, other)) continue;

    if (symbol != name) continue;

    noteAc.add_note(0x13, "pepp.mmios", name.c_str(), static_cast<ELFIO::Elf_Word>(name.size() + 1));
  }
}

namespace {
// Find the first defined symbol called name in any symbol table or false if there is none.
bool findDefinedSymbol(const ELFIO::elfio &elf, const std::string &name, ELFIO::Elf64_Addr &value,
                       ELFIO::Elf_Xword &size) {
  for (const auto &sec : elf.sections) {
    if (sec->get_type() != ELFIO::SHT_SYMTAB) continue;
    const ELFIO::const_symbol_section_accessor symbols(elf, &*sec);
    for (ELFIO::Elf_Xword it = 1; it < symbols.get_symbols_num(); it++) {
      std::string candidate;
      unsigned char bind, type, other;
      ELFIO::Elf_Half index;
      if (!symbols.get_symbol(it, candidate, value, size, bind, type, index, other)) continue;
      if (candidate == name && index != ELFIO::SHN_UNDEF) return true;
    }
  }
  return false;
}
} // namespace

std::vector<obj::AddressedIO> obj::getMMIODeclarations(const ELFIO::elfio &elf) {
  auto noteSec = getMMIONoteSection(elf);
  if (noteSec == nullptr) return {};
  auto noteAc = ELFIO::const_note_section_accessor(elf, noteSec);
  std::vector<obj::AddressedIO> ret{};
  ELFIO::Elf_Word noteType = 0, descSize = 0;
  std::string name;
  char *desc = 0;
  for (int it = 0; it < noteAc.get_notes_num(); it++) {
    // Check that note exists and is from me.
    if (!noteAc.get_note(it, noteType, name, desc, descSize)) continue;
    else if (name != "pepp.mmios") continue;
    // The descriptor is the NUL-terminated name of the port's symbol.
    name = std::string(desc, strnlen(desc, descSize));
    ELFIO::Elf64_Addr value = 0;
    ELFIO::Elf_Xword size = 0;
    if (!findDefinedSymbol(elf, name, value, size)) continue;
    IO::Type type;
    switch (noteType) {
    case 0x11: type = IO::Type::kInput; break;
    case 0x12: type = IO::Type::kOutput; break;
    case 0x13: type = IO::Type::kIDE; break;
    }
    if (noteType == 0x11 || noteType == 0x12) {
      ret.push_back(obj::AddressedIO{{.name = name, .type = type},
                                     static_cast<uint16_t>(value),
                                     static_cast<uint16_t>(value + std::max<decltype(size)>(size - 1, 0))});
    } else if (noteType == 0x13) {
      ret.push_back(obj::AddressedIO{{.name = name, .type = type},
                                     static_cast<uint16_t>(value),
                                     // IDE uses 8 bytes worth of registers.
                                     static_cast<uint16_t>(value + 7)});
    }
  }
  return ret;
}
