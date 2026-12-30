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

#include "core/langs/asmb/elf_output.hpp"
#include <algorithm>
#include <map>
#include <optional>
#include <ranges>
#include <set>
#include <stdexcept>
#include "core/compile/symbol/entry.hpp"
#include "core/compile/symbol/value.hpp"
#include "core/formats/elf/enums_sections.hpp"
#include "core/formats/elf/packed_access_relocations.hpp"
#include "core/formats/elf/packed_access_symbol.hpp"
#include "core/formats/elf/packed_ops.hpp"
#include "core/langs/asmb/context.hpp"
#include "core/langs/asmb/debug_sections.hpp"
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

SymbolType type_of(const pepp::core::symbol::Entry &entry) {
  if (!entry.type && !entry.value) return SymbolType::STT_NOTYPE;
  switch (entry.type ? *entry.type : entry.value->type()) {
  case pepp::core::symbol::Type::Code: return SymbolType::STT_FUNC;
  case pepp::core::symbol::Type::Object: [[fallthrough]];
  case pepp::core::symbol::Type::Common: [[fallthrough]];
  case pepp::core::symbol::Type::Constant: return SymbolType::STT_OBJECT;
  case pepp::core::symbol::Type::Section: return SymbolType::STT_SECTION;
  default: return SymbolType::STT_NOTYPE;
  }
}

u64 value_of(const pepp::core::symbol::Entry &entry) { return entry.value ? entry.value->value()() : 0; }

// As in GNU as, a code label without .SIZE has size 0. A data label keeps its line's size, which mmio.hpp reads.
u64 size_of(const pepp::core::symbol::Entry &entry) {
  if (entry.size) return *entry.size;
  else if (!entry.value || entry.value->type() == pepp::core::symbol::Type::Code) return 0;
  else return entry.value->size();
}

// A constant belongs to no section, and an undefined symbol has none to point at.
u16 shndx_of(const pepp::core::symbol::Entry &entry) {
  if (entry.is_undefined()) return bits::to_underlying(SectionIndices::SHN_UNDEF);
  else if (entry.is_constant()) return bits::to_underlying(SectionIndices::SHN_ABS);
  else if (entry.value && entry.value->type() == pepp::core::symbol::Type::Common)
    return bits::to_underlying(SectionIndices::SHN_COMMON);
  return entry.section_index;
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
void add_file_symbols(
    PackedSymbolWriter<B, E> &writer, StringTableBuilder &names,
    const std::vector<std::pair<pepp::tc::asmb::SectionDescriptor, std::vector<pepp::tc::MachineIR *>>> &prog) {
  for (const auto *line : prog | std::views::values | std::views::join) {
    if (line->type() != pepp::tc::FileDirective::TYPE) continue;
    const auto *file = static_cast<const pepp::tc::FileDirective *>(line);
    if (file->number) continue;
    PackedElfSymbol<B, E> symbol;
    symbol.st_shndx = bits::to_underlying(SectionIndices::SHN_ABS);
    symbol.set_type(SymbolType::STT_FILE);
    symbol.set_bind(SymbolBinding::STB_LOCAL);
    symbol.st_name = names.add(std::get<pepp::tc::asmb::String>(file->name.operand).bytes);
    writer.add_symbol(std::move(symbol));
  }
}

// Must be written after all sections which define symbols to avoid having to update st_shndx values later.
template <ElfBits B, ElfEndian E>
WrittenSymbols
write_symbols(PackedGrowableElfFile<B, E> &elf,
              const std::vector<std::pair<pepp::tc::asmb::SectionDescriptor, std::vector<pepp::tc::MachineIR *>>> &prog,
              const pepp::core::symbol::LeafTable &table,
              const std::set<const pepp::core::symbol::Entry *> &preserved) {
  using namespace pepp::core::symbol;
  using Symbol = PackedElfSymbol<B, E>;
  std::vector<LeafTable::entry_ptr_t> symbols;
  enumerate(table, symbols);
  // Erase local labels that are not referenced by relocations.
  std::erase_if(symbols, [&](const auto &entry) {
    if (entry->value && entry->value->type() == Type::Deleted) return true;
    return !entry->is_undefined() && pepp::tc::asmb::is_local_label(*entry) && !preserved.contains(entry.get());
  });
  // ELF requires every local precede any non-local. Within partitions, sort by name to make output deterministic.
  std::sort(symbols.begin(), symbols.end(), [](const auto &lhs, const auto &rhs) {
    const bool left_local = binding_of(*lhs) == SymbolBinding::STB_LOCAL;
    const bool right_local = binding_of(*rhs) == SymbolBinding::STB_LOCAL;
    if (left_local != right_local) return left_local;
    return lhs->name < rhs->name;
  });

  const auto strtab = add_named_section(elf, ".strtab", SectionTypes::SHT_STRTAB);
  const auto symtab = add_named_symtab(elf, ".symtab", strtab);
  elf.section_headers[symtab].sh_addralign = sizeof(word<B>);
  PackedSymbolWriter<B, E> writer(elf, symtab);
  WrittenSymbols ret{.symtab = symtab, .index = {}, .section = std::vector<u32>(elf.section_headers.size(), 0)};
  StringTableBuilder names;
  // The gABI requires a file's STT_FILE symbol to precede its other local symbols.
  add_file_symbols(writer, names, prog);
  // Create a STT_SECTION symbol for each allocatable section, and for the reserved DWARF sections so that their
  // relocations have a target.
  for (u16 index = 1; index < elf.section_headers.size(); ++index) {
    const word<B> flags = elf.section_headers[index].sh_flags;
    const bool progbits = elf.section_headers[index].sh_type == bits::to_underlying(SectionTypes::SHT_PROGBITS);
    if ((flags & bits::to_underlying(SectionFlags::SHF_ALLOC)) == 0 && !progbits) continue;
    Symbol symbol;
    // Assign the base address of the section as the section symbol's value. This makes it trivial to compute Pep/10
    // S+A relocations.
    symbol.st_value = elf.section_headers[index].sh_addr;
    symbol.st_shndx = index;
    symbol.set_type(SymbolType::STT_SECTION);
    symbol.set_bind(SymbolBinding::STB_LOCAL);
    ret.section[index] = writer.add_symbol(std::move(symbol));
  }
  for (const auto &ptr : symbols) {
    const auto &entry = *ptr;
    Symbol symbol;
    symbol.st_name = names.add(entry.name);
    symbol.st_value = static_cast<word<B>>(value_of(entry));
    symbol.st_size = static_cast<word<B>>(size_of(entry));
    symbol.st_shndx = shndx_of(entry);
    symbol.set_type(type_of(entry));
    symbol.set_bind(binding_of(entry));
    symbol.set_visibility(visibility_of(entry.visibility));
    ret.index[&entry] = writer.add_symbol(std::move(symbol));
  }
  writer.finalize_names(names);
  // Already sorted (no indices move) but this will update sh_info to point to the first non-local symbol.
  if (writer.symbol_count() > 0) writer.arrange_local_symbols();
  return ret;
}

// Must follow write_symbols, since relocations name their symbol by index.
template <ElfBits B, ElfEndian E>
void write_relocations(
    PackedGrowableElfFile<B, E> &elf,
    const std::vector<std::pair<pepp::tc::asmb::SectionDescriptor, std::vector<pepp::tc::MachineIR *>>> &prog,
    const pepp::tc::asmb::ProgramObjectCodeResult &object_code, const WrittenSymbols &symbols, ElfMachineType machine) {
  for (u32 it = 0; it < prog.size(); it++) {
    const auto &relocs = object_code.relocations[it];
    if (relocs.empty()) continue;
    const auto &desc = prog[it].first;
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
      const u32 symbol = local ? symbols.section.at(entry.section_index) : symbols.index.at(&entry);
      if (symbol == 0) throw std::logic_error("No symbol to relocate against");
      // A symbol's value is already an offset into its section.
      sword<B> addend = local ? static_cast<sword<B>>(value_of(entry)) : 0;
      addend += static_cast<sword<B>>(rel.target.addend); // From `symbol + constant`.
      writer.add_rela(rel.section_offset, rel.type, symbol, addend);
    }
  }
}

template <ElfBits B, ElfEndian E>
pepp::tc::asmb::ElfResult
build(ElfMachineType machine,
      const std::vector<std::pair<pepp::tc::asmb::SectionDescriptor, std::vector<pepp::tc::MachineIR *>>> &prog,
      const pepp::tc::asmb::ProgramObjectCodeResult &object_code, const pepp::core::symbol::LeafTable &symbols,
      const pepp::tc::asmb::DebugLineFiles &files) {
  pepp::tc::asmb::ElfResult ret;
  using File = PackedGrowableElfFile<B, E>;
  using enum ElfFileType;
  using enum ElfABI;
  // emplace returns the alternative it built, so the variant owns the file and we keep a typed pointer to fill it.
  auto *elf = ret.elf.emplace<std::unique_ptr<File>>(std::make_unique<File>(ET_REL, machine, ELFOSABI_NONE)).get();
  // The null section and .shstrtab come first; SectionDescriptor::section_base_index accounts for them.
  ensure_section_header_table(*elf);

  for (u32 it = 0; it < prog.size(); it++) {
    const auto &desc = prog[it].first;
    SPDLOG_INFO("{} creating", desc.name);
    const auto sh_type = desc.flags.z ? SectionTypes::SHT_NOBITS : SectionTypes::SHT_PROGBITS;
    const auto index = add_named_section(*elf, desc.name, sh_type);
    if (index != desc.section_index) throw std::logic_error("Mismatch in pre-computed section index");

    auto &shdr = elf->section_headers[index];
    auto flags = desc.flags.alloc ? bits::to_underlying(SectionFlags::SHF_ALLOC) : 0;
    if (desc.flags.x) flags |= bits::to_underlying(SectionFlags::SHF_EXECINSTR);
    if (desc.flags.w) flags |= bits::to_underlying(SectionFlags::SHF_WRITE);
    shdr.sh_flags = flags;
    // The linker can place another object's code before this section, so require the alignment of an instruction.
    shdr.sh_addralign =
        desc.flags.x ? std::max<u32>(desc.alignment, min_instruction_alignment(machine)) : desc.alignment;
    // Layout sizes sections from their data, which NOBITS has none of.
    if (desc.flags.z) shdr.sh_size = desc.byte_count;
    // Shares the assembler's object code rather than copying it.
    else elf->section_data[index] = std::make_shared<BlockStorage::BlockStorageSlice>(object_code.section_slices[it]);
  }
  // write_symbols() adds a symbol for each section, so reserve the sections filled later by write_debug_info().
  if (files.debug_info) {
    const auto reserve = [&](std::string_view name) {
      const auto index = add_named_section(*elf, name, SectionTypes::SHT_PROGBITS);
      elf->section_headers[index].sh_addralign = 1;
    };
    for (const auto *name : pepp::tc::asmb::debugSections) reserve(name);
    if (files.cie) reserve(pepp::tc::asmb::debugFrameSection);
  }
  const auto written = write_symbols(*elf, prog, symbols, preserved_symbols(object_code, machine));
  write_relocations(*elf, prog, object_code, written, machine);
  return ret;
}
} // namespace

pepp::tc::asmb::ElfResult
pepp::tc::asmb::sections_to_elf(ElfBits bits, ElfEndian endian, ElfMachineType machine,
                                const std::vector<std::pair<SectionDescriptor, std::vector<MachineIR *>>> &prog,
                                const ProgramObjectCodeResult &object_code,
                                const pepp::core::symbol::LeafTable &symbols, const DebugLineFiles &files) {
  using enum ElfBits;
  using enum ElfEndian;
  if (bits == b32 && endian == le) return build<b32, le>(machine, prog, object_code, symbols, files);
  else if (bits == b32) return build<b32, be>(machine, prog, object_code, symbols, files);
  else if (endian == le) return build<b64, le>(machine, prog, object_code, symbols, files);
  else return build<b64, be>(machine, prog, object_code, symbols, files);
}

std::vector<u8> pepp::tc::asmb::elf_bytes(ElfResult &result) { return pepp::bts::elf_bytes(result.elf); }

void pepp::tc::asmb::write_elf(ElfResult &result, std::ostream &out) { pepp::bts::write_elf(result.elf, out); }

pepp::bts::AnyInputElf pepp::tc::asmb::to_input_elf(ElfResult &result, std::optional<std::string> path) {
  return pepp::bts::to_input_elf(result.elf, nullptr, std::move(path));
}
