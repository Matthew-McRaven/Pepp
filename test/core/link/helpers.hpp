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
#include <catch.hpp>
#include <fstream>
#include <initializer_list>
#include <memory>
#include <string>
#include <string_view>
#include <vector>
#include "core/formats/ar/packed_archive.hpp"
#include "core/formats/elf/packed_access_relocations.hpp"
#include "core/formats/elf/packed_io.hpp"
#include "core/formats/elf/packed_ops.hpp"
#include "core/link/link_context.hpp"
#include "core/link/symbol_resolution.hpp"

namespace link_test {
using namespace pepp::bts;
using namespace pepp::link;

struct TestSymbol {
  std::string_view name;
  bool defined;
  SymbolBinding bind = SymbolBinding::STB_GLOBAL;
  SymbolType type = SymbolType::STT_NOTYPE;
  SymbolVisibility visibility = SymbolVisibility::STV_DEFAULT;
  // Defined in SHN_COMMON rather than .text.
  bool common = false;
  u32 size = 0;
  // A common symbol's alignment.
  u32 value = 0;
};
using Symbols = std::initializer_list<TestSymbol>;

// An object with .text, and a symbol table holding symbols unless it is empty.
template <ElfBits B = ElfBits::b32, ElfEndian E = ElfEndian::le> PackedGrowableElfFile<B, E> elf_of(Symbols symbols) {
  PackedGrowableElfFile<B, E> elf(ElfFileType::ET_REL, ElfMachineType::EM_PEP10, ElfABI::ELFOSABI_NONE);
  ensure_section_header_table(elf);
  const auto text = add_named_section(elf, ".text", SectionTypes::SHT_PROGBITS);
  if (symbols.size() == 0) return elf;
  const auto symtab = add_named_symtab(elf, ".symtab", add_named_section(elf, ".strtab", SectionTypes::SHT_STRTAB));
  PackedSymbolWriter<B, E> writer(elf, symtab);
  StringTableBuilder names;
  for (const auto &symbol : symbols) {
    PackedElfSymbol<B, E> sym;
    sym.set_bind(symbol.bind);
    sym.set_type(symbol.type);
    sym.set_visibility(symbol.visibility);
    sym.st_size = symbol.size;
    sym.st_value = symbol.value;
    sym.st_shndx = symbol.common ? bits::to_underlying(SectionIndices::SHN_COMMON) : symbol.defined ? text : 0;
    sym.st_name = names.add(symbol.name);
    writer.add_symbol(std::move(sym));
  }
  writer.finalize_names(names);
  writer.arrange_local_symbols();
  return elf;
}
// Represents a section to add to an object. A NOBITS section is size bytes long. Other sections hold bytes, or size 0s
// if bytes is empty.
struct SectionSpec {
  std::string_view name;
  SectionTypes type = SectionTypes::SHT_PROGBITS;
  SectionFlags flags{};
  u64 size = 0;
  u64 alignment = 1;
  std::vector<char> bytes = {};
  u64 address = 0;
};

// An object with null, .shstrtab, then a section for each spec, in order.
template <ElfBits B = ElfBits::b32, ElfEndian E = ElfEndian::le>
PackedGrowableElfFile<B, E> elf_with(std::initializer_list<SectionSpec> specs, ElfFileType type = ElfFileType::ET_REL) {
  PackedGrowableElfFile<B, E> elf(type, ElfMachineType::EM_PEP10, ElfABI::ELFOSABI_NONE);
  ensure_section_header_table(elf);
  for (const auto &spec : specs) {
    const auto index = add_named_section(elf, spec.name, spec.type);
    auto &header = elf.section_headers[index];
    header.sh_flags = bits::to_underlying(spec.flags);
    header.sh_size = spec.size;
    header.sh_addralign = spec.alignment;
    header.sh_addr = spec.address;
    if (spec.type == SectionTypes::SHT_NOBITS) continue;
    auto bytes = spec.bytes.empty() ? std::vector<char>(spec.size) : spec.bytes;
    elf.section_data[index] = std::make_shared<BlockStorage>(std::move(bytes));
  }
  return elf;
}

// A global symbol to add to an object. It is undefined if section is 0.
struct SymbolSpec {
  std::string_view name;
  u16 section = 0;
  u32 value = 0;
};

// A relocation of the section at index target.
struct RelaSpec {
  u16 target;
  u32 offset;
  RelocationsPep type;
  std::string_view symbol;
  i32 addend = 0;
};

// Returns an object with null, .shstrtab, then a section for each spec, so that the first spec is section 2. A symbol
// table and relocation sections follow.
inline AnyInputElf object_with(std::initializer_list<SectionSpec> specs, std::initializer_list<SymbolSpec> symbols,
                               std::initializer_list<RelaSpec> relocations = {},
                               ElfFileType type = ElfFileType::ET_REL) {
  auto elf = elf_with(specs, type);
  const auto strtab = add_named_section(elf, ".strtab", SectionTypes::SHT_STRTAB);
  const auto symtab = add_named_symtab(elf, ".symtab", strtab);
  PackedSymbolWriter<ElfBits::b32, ElfEndian::le> writer(elf, symtab);
  StringTableBuilder names;
  for (const auto &spec : symbols) {
    PackedElfSymbol<ElfBits::b32, ElfEndian::le> symbol;
    symbol.set_bind(SymbolBinding::STB_GLOBAL);
    symbol.st_value = spec.value;
    symbol.st_shndx = spec.section;
    symbol.st_name = names.add(spec.name);
    writer.add_symbol(std::move(symbol));
  }
  writer.finalize_names(names);
  writer.arrange_local_symbols();
  for (const auto &spec : relocations) {
    const auto name = ".rela" + std::string(section_name(elf, spec.target));
    // Adding a section may reallocate the section tables, which invalidates writer. Look the symbol up afresh.
    PackedRelocationWriter<ElfBits::b32, ElfEndian::le> rela(elf, add_named_rela(elf, name, symtab, spec.target));
    const PackedSymbolReader<ElfBits::b32, ElfEndian::le> symbols(elf, symtab);
    rela.add_rela(spec.offset, bits::to_underlying(spec.type), symbols.find_symbol(spec.symbol), spec.addend);
  }
  return to_input_elf(elf);
}

template <ElfBits B = ElfBits::b32, ElfEndian E = ElfEndian::le> AnyInputElf object_of(Symbols symbols) {
  auto elf = elf_of<B, E>(symbols);
  return to_input_elf(elf);
}
inline std::vector<u8> bytes_of(Symbols symbols) {
  auto elf = elf_of(symbols);
  return elf_bytes(elf);
}

inline void write_bytes(const std::string &fname, const std::vector<u8> &bytes) {
  std::ofstream(fname, std::ios::binary).write(reinterpret_cast<const char *>(bytes.data()), bytes.size());
}

// An archive with one member for each entry of members. Names are 0.o, 1.o, ...
inline PackedGrowableArchive archive_of(std::initializer_list<Symbols> members) {
  PackedGrowableArchive ret;
  for (const auto &symbols : members) {
    const auto bytes = bytes_of(symbols);
    const auto name = std::to_string(ret.member_count()) + ".o";
    REQUIRE(ret.add_member(name, std::make_shared<BlockStorage>(std::vector<char>(bytes.begin(), bytes.end()))));
  }
  return ret;
}
inline std::vector<u8> archive_bytes_of(std::initializer_list<Symbols> members) {
  auto archive = archive_of(members);
  return archive_bytes(archive).value();
}

inline std::vector<Diagnostic> entries_of(const Diagnostics &diagnostics) {
  return {diagnostics.begin(), diagnostics.end()};
}

// Looks up the entry of a file's symbol index or fail the test.
inline auto entry_of(const InputSymbols &table) {
  return [&table](ElfFileID file, u32 index) {
    const auto id = table.find(file, index);
    REQUIRE(id);
    return *id;
  };
}
// Returns the serialized output re-read as an input file.
template <ElfBits B, ElfEndian E> PackedInputElfFile<B, E> reread(pepp::bts::AnyGrowableElf &elf) {
  const auto bytes = elf_bytes(elf);
  return PackedInputElfFile<B, E>(std::make_shared<BufferSource>(std::vector<char>(bytes.begin(), bytes.end())));
}

// Returns the output of a link as an input file.
template <ElfBits B, ElfEndian E> PackedInputElfFile<B, E> reread(const LinkContext &context) {
  REQUIRE(context.output);
  return PackedInputElfFile<B, E>(context.output);
}

} // namespace link_test
