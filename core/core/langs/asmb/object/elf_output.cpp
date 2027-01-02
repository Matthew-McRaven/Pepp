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

#include "core/langs/asmb/object/elf_output.hpp"
#include <algorithm>
#include <map>
#include <ranges>
#include <set>
#include <stdexcept>
#include "core/compile/ir_machine/line/directive.hpp"
#include "core/compile/symbol/entry.hpp"
#include "core/formats/elf/enums_sections.hpp"
#include "core/formats/elf/packed_access_relocations.hpp"
#include "core/formats/elf/packed_access_symbol.hpp"
#include "core/formats/elf/packed_ops.hpp"
#include "core/langs/asmb/debug/sections.hpp"
#include "core/langs/asmb/object/elf_symbol.hpp"
#include "spdlog/spdlog.h"

namespace {
using namespace pepp::bts;

// An undefined symbol must be defined by another object file, so it must be visible to them.
SymbolBinding binding_of(const pepp::core::symbol::Entry &entry) {
  switch (entry.binding) {
  case pepp::core::symbol::Binding::Global: return SymbolBinding::STB_GLOBAL;
  case pepp::core::symbol::Binding::Weak: return SymbolBinding::STB_WEAK;
  default: return entry.is_undefined() ? SymbolBinding::STB_GLOBAL : SymbolBinding::STB_LOCAL;
  }
}

SymbolVisibility visibility_of(pepp::core::symbol::Visibility visibility) {
  switch (visibility) {
  case pepp::core::symbol::Visibility::Internal: return SymbolVisibility::STV_INTERNAL;
  case pepp::core::symbol::Visibility::Hidden: return SymbolVisibility::STV_HIDDEN;
  case pepp::core::symbol::Visibility::Protected: return SymbolVisibility::STV_PROTECTED;
  default: return SymbolVisibility::STV_DEFAULT;
  }
}

struct WrittenSymbols {
  u16 symtab;
  std::map<const pepp::core::symbol::Entry *, u32> index;
  std::vector<u32> section; // Section symbol index in symtab for each section header index or 0 if non-existent.
};

// Returns true if a relocation must keep its symbol rather than become a section symbol plus an offset.
bool no_rewrite_relative(ElfMachineType machine, u32 type) {
  if (machine != ElfMachineType::EM_RISCV) return false;
  using enum RelocationsRISCV;
  switch (static_cast<RelocationsRISCV>(type)) {
  // Linkers find the paired R_RISCV_PCREL_HI20 at the address of this symbol.
  case R_RISCV_PCREL_LO12_I: [[fallthrough]];
  case R_RISCV_PCREL_LO12_S: return true;
  // GNU ld adds the addend of these relocations instead of subtracting it.
  case R_RISCV_SUB8: [[fallthrough]];
  case R_RISCV_SUB16: [[fallthrough]];
  case R_RISCV_SUB32: return true;
  default: return false;
  }
}

// Symbols that must not be replaced with section-relative relocation entries.
std::set<const pepp::core::symbol::Entry *>
preserved_symbols(const pepp::tc::asmb::ProgramObjectCodeResult &object_code, ElfMachineType machine) {
  std::set<const pepp::core::symbol::Entry *> ret;
  for (const auto &relocations : object_code.relocations)
    for (const auto &relocation : relocations)
      if (no_rewrite_relative(machine, relocation.type)) ret.insert(relocation.target.symbol);
  return ret;
}

template <ElfBits B, ElfEndian E>
void add_file_symbols(PackedSymbolWriter<B, E> &writer, StringTableBuilder &names,
                      const std::vector<pepp::tc::asmb::Section> &prog) {
  for (const auto *line : prog | std::views::transform(&pepp::tc::asmb::Section::lines) | std::views::join) {
    if (line->type() != pepp::tc::FileDirective::TYPE) continue;
    const auto *file = static_cast<const pepp::tc::FileDirective *>(line);
    if (file->number) continue;
    PackedElfSymbol<B, E> symbol;
    symbol.st_shndx = bits::to_underlying(SectionIndices::SHN_ABS);
    symbol.set_type(SymbolType::STT_FILE);
    symbol.set_bind(SymbolBinding::STB_LOCAL);
    symbol.st_name = names.add(file->name.bytes);
    writer.add_symbol(std::move(symbol));
  }
}

// Returns the symbols to write to .symtab, in order.
std::vector<pepp::core::symbol::Entry *>
symbols_to_write(const pepp::core::symbol::SymbolTable &table,
                 const std::set<const pepp::core::symbol::Entry *> &preserved) {
  std::vector<pepp::core::symbol::Entry *> ret;
  pepp::core::symbol::enumerate(table, ret);
  // Erase local labels that are not referenced by relocations.
  std::erase_if(ret, [&](const auto &entry) {
    return !entry->is_undefined() && pepp::tc::asmb::is_local_label(*entry) && !preserved.contains(entry);
  });
  // ELF requires every local precede any non-local. Within partitions, sort by name to make output deterministic.
  std::sort(ret.begin(), ret.end(), [](const auto &lhs, const auto &rhs) {
    const bool left_local = binding_of(*lhs) == SymbolBinding::STB_LOCAL;
    const bool right_local = binding_of(*rhs) == SymbolBinding::STB_LOCAL;
    if (left_local != right_local) return left_local;
    return lhs->name < rhs->name;
  });
  return ret;
}

// Adds the section symbols, and returns their indices as stored in WrittenSymbols::section.
template <ElfBits B, ElfEndian E>
std::vector<u32> add_section_symbols(PackedSymbolWriter<B, E> &writer, const PackedGrowableElfFile<B, E> &elf) {
  std::vector<u32> ret(elf.section_headers.size(), 0);
  // Create a STT_SECTION symbol for each allocatable section, and for the reserved DWARF sections so that their
  // relocations have a target.
  for (u16 index = 1; index < elf.section_headers.size(); ++index) {
    const word<B> flags = elf.section_headers[index].sh_flags;
    const bool progbits = elf.section_headers[index].sh_type == bits::to_underlying(SectionTypes::SHT_PROGBITS);
    if ((flags & bits::to_underlying(SectionFlags::SHF_ALLOC)) == 0 && !progbits) continue;
    PackedElfSymbol<B, E> symbol;
    // Assign the base address of the section as the section symbol's value. This makes it trivial to compute Pep/10
    // S+A relocations.
    symbol.st_value = elf.section_headers[index].sh_addr;
    symbol.st_shndx = index;
    symbol.set_type(SymbolType::STT_SECTION);
    symbol.set_bind(SymbolBinding::STB_LOCAL);
    ret[index] = writer.add_symbol(std::move(symbol));
  }
  return ret;
}

// Returns the .symtab entry of a symbol, and adds its name to the string table.
template <ElfBits B, ElfEndian E>
PackedElfSymbol<B, E> to_packed_symbol(const pepp::core::symbol::Entry &entry, StringTableBuilder &names) {
  PackedElfSymbol<B, E> ret;
  ret.st_name = names.add(entry.name);
  ret.st_value = static_cast<word<B>>(pepp::tc::asmb::elf_value_of(entry));
  ret.st_size = static_cast<word<B>>(pepp::tc::asmb::elf_size_of(entry));
  ret.st_shndx = pepp::tc::asmb::elf_section_of(entry);
  ret.set_type(pepp::tc::asmb::elf_type_of(entry));
  ret.set_bind(binding_of(entry));
  ret.set_visibility(visibility_of(entry.visibility));
  return ret;
}

// Must be written after all sections which define symbols to avoid having to update st_shndx values later.
template <ElfBits B, ElfEndian E>
WrittenSymbols write_symbols(PackedGrowableElfFile<B, E> &elf, const std::vector<pepp::tc::asmb::Section> &prog,
                             const pepp::core::symbol::SymbolTable &table,
                             const std::set<const pepp::core::symbol::Entry *> &preserved) {
  const auto symbols = symbols_to_write(table, preserved);
  const auto strtab = add_named_section(elf, ".strtab", SectionTypes::SHT_STRTAB);
  const auto symtab = add_named_symtab(elf, ".symtab", strtab);
  elf.section_headers[symtab].sh_addralign = sizeof(word<B>);
  PackedSymbolWriter<B, E> writer(elf, symtab);
  StringTableBuilder names;
  // The gABI requires a file's STT_FILE symbol to precede its other local symbols.
  add_file_symbols(writer, names, prog);
  WrittenSymbols ret{.symtab = symtab, .index = {}, .section = add_section_symbols(writer, elf)};
  for (const auto *entry : symbols) ret.index[entry] = writer.add_symbol(to_packed_symbol<B, E>(*entry, names));
  writer.finalize_names(names);
  // Already sorted (no indices move) but this will update sh_info to point to the first non-local symbol.
  if (writer.symbol_count() > 0) writer.arrange_local_symbols();
  return ret;
}

// Must follow write_symbols, since relocations name their symbol by index.
template <ElfBits B, ElfEndian E>
void write_relocations(PackedGrowableElfFile<B, E> &elf, const std::vector<pepp::tc::asmb::Section> &prog,
                       const pepp::tc::asmb::ProgramObjectCodeResult &object_code, const WrittenSymbols &symbols,
                       ElfMachineType machine) {
  for (u32 it = 0; it < prog.size(); it++) {
    const auto &relocs = object_code.relocations[it];
    if (relocs.empty()) continue;
    const auto &desc = prog[it].descriptor;
    const auto rela = add_named_rela(elf, ".rela" + desc.name, symbols.symtab, desc.section_index);
    elf.section_headers[rela].sh_flags = bits::to_underlying(SectionFlags::SHF_INFO_LINK);
    elf.section_headers[rela].sh_addralign = sizeof(word<B>);
    PackedRelocationWriter<B, E> writer(elf, rela);
    for (const auto &rel : relocs) {
      const auto &entry = *rel.target.symbol;
      // Local symbols (other than section symbols) might be dropped. Give them an addend which is equal to the distance
      // between the section symbol and the local symbol. In the local case, replace the requested symbol with the
      // section symbol unless the assembler specifically requested the symbol be preserved as-is.
      const bool local = !no_rewrite_relative(machine, rel.type) && binding_of(entry) == SymbolBinding::STB_LOCAL;
      const u32 symbol = local ? symbols.section.at(pepp::tc::asmb::elf_section_of(entry)) : symbols.index.at(&entry);
      if (symbol == 0) throw std::logic_error("No symbol to relocate against");
      // A symbol's value is already an offset into its section.
      sword<B> addend = local ? static_cast<sword<B>>(numeric_value(entry)) : 0;
      addend += static_cast<sword<B>>(rel.target.addend); // From `symbol + constant`.
      writer.add_rela(rel.section_offset, rel.type, symbol, addend);
    }
  }
}

// Adds the ELF section of a descriptor. A Z section gets a size, and any other section gets the object code.
template <ElfBits B, ElfEndian E>
void add_program_section(PackedGrowableElfFile<B, E> &elf, ElfMachineType machine,
                         const pepp::tc::asmb::SectionDescriptor &desc,
                         const BlockStorage::BlockStorageSlice &object_code) {
  SPDLOG_INFO("{} creating", desc.name);
  const auto sh_type = desc.flags.z ? SectionTypes::SHT_NOBITS : SectionTypes::SHT_PROGBITS;
  const auto index = add_named_section(elf, desc.name, sh_type);
  if (index != desc.section_index) throw std::logic_error("Mismatch in pre-computed section index");

  auto &shdr = elf.section_headers[index];
  auto flags = desc.flags.alloc ? bits::to_underlying(SectionFlags::SHF_ALLOC) : 0;
  if (desc.flags.x) flags |= bits::to_underlying(SectionFlags::SHF_EXECINSTR);
  if (desc.flags.w) flags |= bits::to_underlying(SectionFlags::SHF_WRITE);
  shdr.sh_flags = flags;
  // The linker can place another object's code before this section, so require the alignment of an instruction.
  shdr.sh_addralign = desc.flags.x ? std::max<u32>(desc.alignment, min_instruction_alignment(machine)) : desc.alignment;
  // Layout sizes sections from their data, which NOBITS has none of.
  if (desc.flags.z) shdr.sh_size = desc.byte_count;
  // Shares the assembler's object code rather than copying it.
  else elf.section_data[index] = std::make_shared<BlockStorage::BlockStorageSlice>(object_code);
}

// Adds empty sections to be filled by write_debug_info().
template <ElfBits B, ElfEndian E>
void reserve_debug_sections(PackedGrowableElfFile<B, E> &elf, const pepp::tc::asmb::DebugLineFiles &files) {
  const auto reserve = [&](std::string_view name) {
    const auto index = add_named_section(elf, name, SectionTypes::SHT_PROGBITS);
    elf.section_headers[index].sh_addralign = 1;
  };
  for (const auto *name : pepp::tc::asmb::debugSections) reserve(name);
  if (files.cie) reserve(pepp::tc::asmb::debugFrameSection);
}

template <ElfBits B, ElfEndian E>
pepp::tc::asmb::ElfResult build(ElfMachineType machine, const std::vector<pepp::tc::asmb::Section> &prog,
                                const pepp::tc::asmb::ProgramObjectCodeResult &object_code,
                                const pepp::core::symbol::SymbolTable &symbols,
                                const pepp::tc::asmb::DebugLineFiles &files) {
  pepp::tc::asmb::ElfResult ret;
  using File = PackedGrowableElfFile<B, E>;
  using enum ElfFileType;
  using enum ElfABI;
  // emplace returns the alternative it built, so the variant owns the file and we keep a typed pointer to fill it.
  auto *elf = ret.elf.emplace<std::unique_ptr<File>>(std::make_unique<File>(ET_REL, machine, ELFOSABI_NONE)).get();
  // The null section and .shstrtab come first; SectionDescriptor::section_base_index accounts for them.
  ensure_section_header_table(*elf);

  for (u32 it = 0; it < prog.size(); it++)
    add_program_section(*elf, machine, prog[it].descriptor, object_code.section_slices[it]);
  // Reserve before write_symbols(), so that each debug section gets a section symbol.
  if (files.debug_info) reserve_debug_sections(*elf, files);
  const auto written = write_symbols(*elf, prog, symbols, preserved_symbols(object_code, machine));
  write_relocations(*elf, prog, object_code, written, machine);
  return ret;
}
} // namespace

pepp::tc::asmb::ElfResult pepp::tc::asmb::sections_to_elf(ElfBits bits, ElfEndian endian, ElfMachineType machine,
                                                          const std::vector<Section> &prog,
                                                          const ProgramObjectCodeResult &object_code,
                                                          const pepp::core::symbol::SymbolTable &symbols,
                                                          const DebugLineFiles &files) {
  using enum ElfBits;
  using enum ElfEndian;
  if (bits == b32 && endian == le) return build<b32, le>(machine, prog, object_code, symbols, files);
  else if (bits == b32) return build<b32, be>(machine, prog, object_code, symbols, files);
  else if (endian == le) return build<b64, le>(machine, prog, object_code, symbols, files);
  else return build<b64, be>(machine, prog, object_code, symbols, files);
}

std::vector<u8> pepp::tc::asmb::elf_bytes(ElfResult &result) { return pepp::bts::elf_bytes(result.elf); }

void pepp::tc::asmb::write_elf(ElfResult &result, std::ostream &out) { pepp::bts::write_elf(result.elf, out); }

pepp::bts::AnyInputElf pepp::tc::asmb::to_input_elf(ElfResult &result) { return pepp::bts::to_input_elf(result.elf); }
