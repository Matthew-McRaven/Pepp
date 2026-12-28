/*
 * Copyright (c) 2023-2026 J. Stanley Warford, Matthew McRaven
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

#include "readelf.hpp"
#include <algorithm>
#include <array>
#include <charconv>
#include <expected>
#include <fmt/format.h>
#include <iostream>
#include <optional>
#include <spdlog/spdlog.h>
#include <string>
#include <string_view>
#include <variant>
#include <vector>
#include "core/arch/pepx/asmb/pep_dialect.hpp"
#include "core/arch/pepx/isa/pep_registers.hpp"
#include "core/arch/riscv/isa/rv_base.hpp"
#include "core/formats/dwarf/abbrev.hpp"
#include "core/formats/dwarf/call_frame.hpp"
#include "core/formats/dwarf/die_cu.hpp"
#include "core/formats/dwarf/enum_names.hpp"
#include "core/formats/dwarf/line_program.hpp"
#include "core/formats/dwarf/line_table.hpp"
#include "core/formats/dwarf/print.hpp"
#include "core/formats/elf/enum_names.hpp"
#include "core/formats/elf/packed_access_note.hpp"
#include "core/formats/elf/packed_access_relocations.hpp"
#include "core/formats/elf/packed_access_symbol.hpp"
#include "core/formats/elf/packed_ops.hpp"
#include "core/math/bitmanip/span.hpp"
#include "core/math/bitmanip/strings.hpp"

ReadElfTask::ReadElfTask(Options &opts) : _opts(opts) {}

int ReadElfTask::run() {
  const auto source = pepp::bts::MappedFileSource::open(_opts.elffile);
  const auto file = source ? pepp::bts::try_open_input_elf(source) : std::nullopt;
  if (!file) {
    SPDLOG_WARN("Failed to open elf file: {}", _opts.elffile);
    return 1;
  }
  // Keep printing after an error, but exit non-0.
  bool ok = true;
  if (_opts.file_header) fileHeader(*file);
  if (_opts.section_headers) sectionHeaders(*file);
  if (_opts.program_headers) programHeaders(*file);
  if (_opts.symbols) ok &= symbols(*file);
  if (_opts.notes) ok &= notes(*file);
  if (_opts.relocs) ok &= relocs(*file);
  if (_opts.debug_line) ok &= debug_line(*file);
  if (std::ranges::contains(_opts.debug_dump, "abbrev")) ok &= debug_abbrev(*file);
  if (std::ranges::contains(_opts.debug_dump, "info")) ok &= debug_info(*file);
  if (std::ranges::contains(_opts.debug_dump, "frames")) ok &= debug_frames(*file);
  if (!_opts.dump_strs.empty()) ok &= dump_strs(*file);
  if (!_opts.dump_hex.empty()) ok &= dump_hex(*file);
  return ok ? 0 : 1;
}

void ReadElfTask::fileHeader(const pepp::bts::AnyInputElf &file) const {
  // Follows the layout of GNU readelf -h, with shorter values.
  const auto print = [](const auto &elf) {
    const auto &h = elf->header;
    const auto row = [](std::string_view label, const auto &value) {
      std::cout << fmt::format("  {:<35}{}\n", fmt::format("{}:", label), value);
    };
    std::string magic;
    for (const u8 byte : h.e_ident) magic += fmt::format("{:02x} ", byte);
    std::cout << "ELF Header:\n  Magic:   " << magic << "\n";
    row("Class", pepp::bts::to_string(h.ei_class()));
    row("Data", pepp::bts::to_string(h.ei_data()));
    const auto version = bits::to_underlying(h.ei_version());
    const auto current = bits::to_underlying(pepp::bts::ElfVersion::EV_CURRENT);
    row("Version", version == current ? "1 (current)" : std::to_string(version));
    row("OS/ABI", pepp::bts::to_string(h.ei_osabi()));
    row("ABI Version", int(h.ei_abiversion()));
    row("Type", pepp::bts::to_string(pepp::bts::ElfFileType(u16(h.e_type))));
    row("Machine", pepp::bts::to_string(pepp::bts::ElfMachineType(u16(h.e_machine))));
    row("Version", fmt::format("0x{:x}", u32(h.e_version)));
    row("Entry", fmt::format("0x{:x}", u64(h.e_entry)));
    row("Start of program headers", fmt::format("{} (bytes into file)", u64(h.e_phoff)));
    row("Start of section headers", fmt::format("{} (bytes into file)", u64(h.e_shoff)));
    row("Flags", fmt::format("0x{:x}", u32(h.e_flags)));
    row("Size of this header", fmt::format("{} (bytes)", u16(h.e_ehsize)));
    row("Size of program headers", fmt::format("{} (bytes)", u16(h.e_phentsize)));
    row("Number of program headers", u16(h.e_phnum));
    row("Size of section headers", fmt::format("{} (bytes)", u16(h.e_shentsize)));
    row("Number of section headers", u16(h.e_shnum));
    row("Section header string table index", u16(h.e_shstrndx));
  };
  std::visit(print, file);
}

void ReadElfTask::programHeaders(const pepp::bts::AnyInputElf &file) const {
  const auto print = [](const auto &elf) {
    using pepp::bts::SegmentFlags, pepp::bts::SegmentType;
    const auto &segments = elf->program_headers;
    if (segments.empty()) {
      std::cout << "\nThere are no program headers in this file.\n";
      return;
    }
    std::cout << "\nProgram Headers:\n  Type           Offset   VirtAddr   PhysAddr   FileSiz MemSiz  Flg Align\n";
    for (const auto &segment : segments) {
      const u32 flags = segment.p_flags;
      const auto flag = [flags](SegmentFlags bit, char set) { return (flags & bits::to_underlying(bit)) ? set : ' '; };
      std::cout << fmt::format("  {:<14.14} 0x{:06x} 0x{:08x} 0x{:08x} 0x{:05x} 0x{:05x} {}{}{} 0x{:x}\n",
                               pepp::bts::to_string(SegmentType(u32(segment.p_type))), u64(segment.p_offset),
                               u64(segment.p_vaddr), u64(segment.p_paddr), u64(segment.p_filesz),
                               u64(segment.p_memsz), flag(SegmentFlags::PF_R, 'R'), flag(SegmentFlags::PF_W, 'W'),
                               flag(SegmentFlags::PF_X, 'E'), u64(segment.p_align));
    }
    std::cout << "\n Section to Segment mapping:\n  Segment Sections...\n";
    for (size_t it = 0; it < segments.size(); ++it) {
      std::string names;
      for (u16 section = 1; section < elf->section_headers.size(); ++section)
        if (pepp::bts::section_in_segment(elf->section_headers[section], segments[it]))
          names += fmt::format("{} ", pepp::bts::section_name(*elf, section));
      std::cout << fmt::format("   {:02}     {}\n", it, names);
    }
  };
  std::visit(print, file);
}

void ReadElfTask::sectionHeaders(const pepp::bts::AnyInputElf &file) const {
  const auto print = [](const auto &elf) {
    using pepp::bts::ElfMachineType, pepp::bts::SectionFlags, pepp::bts::SectionTypes;
    const auto machine = ElfMachineType(u16(elf->header.e_machine));
    const auto count = elf->section_headers.size();
    std::vector<std::string> types(count);
    // Start with default widths, growing the variable-sized columns as needed rather than truncating.
    size_t name_width = 17, type_width = 15;
    for (u16 it = 0; it < count; ++it) {
      types[it] = pepp::bts::to_string(SectionTypes(u32(elf->section_headers[it].sh_type)), machine);
      name_width = std::max(name_width, pepp::bts::section_name(*elf, it).size());
      type_width = std::max(type_width, types[it].size());
    }
    std::cout << fmt::format("\nSection Headers:\n  [Nr] {:<{}} {:<{}} Addr     Off    Size   ES Flg Lk Inf Al\n",
                             "Name", name_width, "Type", type_width);
    for (u16 it = 0; it < count; ++it) {
      const auto &section = elf->section_headers[it];
      const auto flags = pepp::bts::section_flags_string(SectionFlags(u64(section.sh_flags)));
      std::cout << fmt::format("  [{:>2}] {:<{}} {:<{}} {:08x} {:06x} {:06x} {:02x} {:>3} {:>2} {:>3} {:>2}\n", it,
                               pepp::bts::section_name(*elf, it), name_width, types[it], type_width,
                               u64(section.sh_addr), u64(section.sh_offset), u64(section.sh_size),
                               u64(section.sh_entsize), flags, u32(section.sh_link), u32(section.sh_info),
                               u64(section.sh_addralign));
    }
    std::cout << "Key to Flags:\n"
                 "  W (write), A (alloc), X (execute), M (merge), S (strings), I (info),\n"
                 "  L (link order), O (extra OS processing required), G (group), T (TLS),\n"
                 "  C (compressed), x (unknown), o (OS specific), E (exclude),\n"
                 "  R (retain), D (mbind), p (processor specific)\n";
  };
  std::visit(print, file);
}

namespace {
template <pepp::bts::ElfBits B, pepp::bts::ElfEndian E>
bool print_one_symbol_table(const pepp::bts::PackedElf<B, E> &elf, u16 index) {
  if (index >= elf.section_headers.size()) {
    std::cerr << "Invalid section index for symbol table: " << index << std::endl;
    return false;
  }
  const pepp::bts::PackedSymbolReader<B, E> reader(elf, index);
  const auto count = reader.symbol_count();
  std::cout << fmt::format("\nSymbol table '{}' contains {} {}:\n", pepp::bts::section_name(elf, index), count,
                           count == 1 ? "entry" : "entries");
  std::cout << "   Num:    Value  Size Type    Bind   Vis      Ndx Name\n";
  for (auto it = reader.begin(); it != reader.end(); ++it) {
    const auto symbol = *it;
    const auto name = reader.get_symbol_name(symbol);
    std::cout << fmt::format("{:>6}: {:08x} {:>5} {:<7} {:<6} {:<7} {:>4} {}\n", it.index(), u64(symbol.st_value),
                             u64(symbol.st_size), pepp::bts::to_string(symbol.st_type()),
                             pepp::bts::to_string(symbol.st_bind()), pepp::bts::to_string(symbol.st_visibility()),
                             pepp::bts::section_index_string(symbol.st_shndx),
                             std::string_view(name.data(), name.size()));
  }
  return true;
}
// Print every SHT_SYMTAB and SHT_DYNSYM.
template <pepp::bts::ElfBits B, pepp::bts::ElfEndian E>
bool print_symbol_tables(const pepp::bts::PackedElf<B, E> &elf) {
  using pepp::bts::SectionTypes;
  bool ok = true;
  for (u16 index = 1; index < elf.section_headers.size(); ++index)
    if (const auto type = SectionTypes(u32(elf.section_headers[index].sh_type));
        type == SectionTypes::SHT_SYMTAB || type == SectionTypes::SHT_DYNSYM)
      ok &= print_one_symbol_table(elf, index);
  return ok;
}
} // namespace

bool ReadElfTask::symbols(const pepp::bts::AnyInputElf &file) const {
  return std::visit([](const auto &elf) { return print_symbol_tables(*elf); }, file);
}

namespace {
// Description bytes are never decoded.
template <pepp::bts::ElfBits B, pepp::bts::ElfEndian E>
bool print_one_note(const pepp::bts::PackedElf<B, E> &elf, u16 index) {
  if (index >= elf.section_headers.size()) {
    std::cerr << "Invalid section index for note: " << index << std::endl;
    return false;
  }
  const pepp::bts::PackedNoteReader<B, E> reader(elf, index);
  std::cout << "\nDisplaying notes found in: " << pepp::bts::section_name(elf, index)
            << "\n  Owner                Data size \tDescription\n";
  for (const auto &note : reader) {
    // n_namesz counts the owner's terminating NUL.
    auto owner = std::string_view(note.name.data(), note.name.size());
    while (!owner.empty() && owner.back() == '\0') owner.remove_suffix(1);
    std::cout << fmt::format("  {:<20} 0x{:08x}\t{}\n", owner, note.descsz,
                             pepp::bts::note_type_string(owner, note.type));
    if (note.desc.empty()) continue;
    std::cout << "   description data: ";
    for (const char byte : note.desc) std::cout << fmt::format("{:02x} ", u8(byte));
    std::cout << "\n";
  }
  return true;
}

// Print every SHT_NOTE section.
template <pepp::bts::ElfBits B, pepp::bts::ElfEndian E> bool print_notes(const pepp::bts::PackedElf<B, E> &elf) {
  bool ok = true;
  for (u16 index = 1; index < elf.section_headers.size(); ++index)
    if (u32(elf.section_headers[index].sh_type) == (u32)pepp::bts::SectionTypes::SHT_NOTE)
      ok &= print_one_note(elf, index);
  return ok;
}
} // namespace

bool ReadElfTask::notes(const pepp::bts::AnyInputElf &file) const {
  return std::visit([](const auto &elf) { return print_notes(*elf); }, file);
}

namespace {
// Print the columns shared by REL and RELA entries, up to the symbol name. Returns false if the entry has no symbol,
// in which case GNU leaves the value and name columns blank.
template <pepp::bts::ElfBits B, pepp::bts::ElfEndian E, class Entry>
bool print_relocation_prefix(const pepp::bts::PackedElf<B, E> &elf, const pepp::bts::PackedSymbolReader<B, E> &symbols,
                             pepp::bts::ElfMachineType machine, const Entry &entry) {
  const auto type_name = pepp::bts::relocation_type_string(u32(entry.r_type()), machine);
  std::cout << fmt::format("{:08x}  {:08x} {:<17.17}", u64(entry.r_offset), u64(entry.r_info), type_name);
  const u32 index = entry.r_sym();
  if (index == 0) return false;
  const auto symbol = symbols.get_symbol(index);
  const auto raw = symbols.get_symbol_name(index);
  auto name = std::string(raw.data(), raw.size());
  // Section symbols usually have no name, but show the name of the section for convenience.
  if (name.empty() && symbol.st_type() == pepp::bts::SymbolType::STT_SECTION)
    name = pepp::bts::section_name(elf, symbol.st_shndx);
  std::cout << fmt::format(" {:08x}   {}", u64(symbol.st_value), name);
  return true;
}

template <pepp::bts::ElfBits B, pepp::bts::ElfEndian E>
void print_rel(const pepp::bts::PackedElf<B, E> &elf, const pepp::bts::PackedSymbolReader<B, E> &symbols,
               pepp::bts::ElfMachineType machine, const pepp::bts::PackedElfRelA<B, E> &entry) {
  print_relocation_prefix(elf, symbols, machine, entry);
  std::cout << "\n";
}

template <pepp::bts::ElfBits B, pepp::bts::ElfEndian E>
void print_rela(const pepp::bts::PackedElf<B, E> &elf, const pepp::bts::PackedSymbolReader<B, E> &symbols,
                pepp::bts::ElfMachineType machine, const pepp::bts::PackedElfRelA<B, E> &entry) {
  const i64 addend = entry.r_addend;
  // Negating INT64_MIN overflows, so take the magnitude unsigned.
  const u64 magnitude = addend < 0 ? 0 - u64(addend) : u64(addend);
  if (print_relocation_prefix(elf, symbols, machine, entry))
    std::cout << fmt::format(" {} {:x}\n", addend < 0 ? '-' : '+', magnitude);
  else std::cout << fmt::format("{}{:x}\n", std::string(12, ' '), addend);
}

template <pepp::bts::ElfBits B, pepp::bts::ElfEndian E>
bool print_one_relocation_section(const pepp::bts::PackedElf<B, E> &elf, u16 index) {
  using pepp::bts::SectionTypes;
  if (index >= elf.section_headers.size()) {
    std::cerr << "Invalid section index for relocations: " << index << std::endl;
    return false;
  }
  const auto machine = pepp::bts::ElfMachineType(u16(elf.header.e_machine));
  const auto &header = elf.section_headers[index];
  const auto name = pepp::bts::section_name(elf, index);
  // The readers throw on a bad sh_link, so reject it here.
  const u32 link = header.sh_link;
  const auto link_type = link < elf.section_headers.size() ? SectionTypes(u32(elf.section_headers[link].sh_type))
                                                            : SectionTypes::SHT_NULL;
  if (link_type != SectionTypes::SHT_SYMTAB && link_type != SectionTypes::SHT_DYNSYM) {
    std::cerr << fmt::format("Relocation section '{}' has sh_link {}, which is not a symbol table\n", name, link);
    return false;
  }
  const bool rela = SectionTypes(u32(header.sh_type)) == SectionTypes::SHT_RELA;
  const u64 entry_size = rela ? sizeof(pepp::bts::PackedElfRelA<B, E>) : sizeof(pepp::bts::PackedElfRel<B, E>);
  if (u64(header.sh_entsize) != entry_size) {
    std::cerr << fmt::format("Section '{}' has an invalid sh_entsize of {:#x}\n", name, u64(header.sh_entsize));
    return false;
  }
  const pepp::bts::PackedRelocationReader<B, E> relocations(elf, index);
  const pepp::bts::PackedSymbolReader<B, E> symbols(elf, link);
  const auto count = relocations.relocation_count();
  std::cout << fmt::format("\nRelocation section '{}' at offset {:#x} contains {} {}:\n", name,
                           u64(header.sh_offset), count, count == 1 ? "entry" : "entries");
  std::cout << (rela ? " Offset     Info    Type            Sym.Value  Sym. Name + Addend\n"
                     : " Offset     Info    Type            Sym.Value  Sym. Name\n");
  for (const auto &entry : relocations)
    if (rela) print_rela(elf, symbols, machine, entry);
    else print_rel(elf, symbols, machine, entry);
  return true;
}

// Print every SHT_REL and SHT_RELA section in the layout of GNU readelf -r.
template <pepp::bts::ElfBits B, pepp::bts::ElfEndian E>
bool print_relocations(const pepp::bts::PackedElf<B, E> &elf) {
  using pepp::bts::SectionTypes;
  bool ok = true;
  for (u16 index = 1; index < elf.section_headers.size(); ++index)
    if (const auto type = SectionTypes(u32(elf.section_headers[index].sh_type));
        type == SectionTypes::SHT_REL || type == SectionTypes::SHT_RELA)
      ok &= print_one_relocation_section(elf, index);
  return ok;
}
} // namespace

bool ReadElfTask::relocs(const pepp::bts::AnyInputElf &file) const {
  return std::visit([](const auto &elf) { return print_relocations(*elf); }, file);
}

namespace {
bool report_read_failure(std::string_view what, std::string_view why) {
  std::cerr << "Failed to read " << what << ": " << why << std::endl;
  return false;
}

// Print the source line program in the layout of GNU readelf -wL, without its View column. In an ET_REL, addresses are
// section offsets, so a Section column follows.
template <pepp::bts::ElfBits B, pepp::bts::ElfEndian E>
bool print_line_table(const pepp::bts::PackedElf<B, E> &elf) {
  const pepp::bts::ElfLineSection line(elf);
  const auto units = line.units();
  if (units.begin() == units.end()) return true;
  const auto absolute = bits::to_underlying(pepp::bts::SectionIndices::SHN_ABS);
  std::cout << "Contents of the .debug_line section:\n";
  for (const auto &unit : units) {
    if (!unit) return report_read_failure("line table", unit.error());
    const auto &files = unit->header.files;
    const auto file = [&](u64 index) -> std::string_view {
      return index < files.size() ? std::string_view(files[index].path) : "<unknown>";
    };
    const pepp::bts::LineProgramReader<E> rows(*unit);
    // Read every row before printing, so that a malformed program prints no rows and the columns fit every row.
    bool sections = false;
    // Fit the longest name instead of padding to GNU's 32 characters.
    size_t name_width = std::string_view("File name").size();
    for (auto it = rows.begin(); it != rows.end(); ++it) {
      if (!*it) return report_read_failure("line table", it->error());
      sections |= line.section_of(*unit, it.address_operand()) != absolute;
      name_width = std::max(name_width, file((*it)->file).size());
    }
    const auto print = [&](std::string_view name, std::string_view line_number, std::string_view address,
                           std::string_view stmt, std::string_view section) {
      auto text = fmt::format("{:<{}}  {:>11}{:>20}{:>8}", name, name_width, line_number, address, stmt);
      if (sections) text += fmt::format("  {}", section);
      while (!text.empty() && text.back() == ' ') text.pop_back();
      std::cout << text << "\n";
    };
    std::cout << fmt::format("\nCU: {}:\n", file(0));
    print("File name", "Line number", "Starting address", "Stmt", "Section");
    for (auto it = rows.begin(); it != rows.end(); ++it) {
      const auto &row = **it;
      const auto index = line.section_of(*unit, it.address_operand());
      const auto address = fmt::format("{:#x}", row.address);
      const auto line_number = row.end_sequence ? std::string("-") : std::to_string(row.line);
      const auto section = index == absolute ? std::string_view() : pepp::bts::section_name(elf, index);
      print(file(row.file), line_number, address, row.is_stmt && !row.end_sequence ? "x" : "", section);
    }
  }
  return true;
}
} // namespace

bool ReadElfTask::debug_line(const pepp::bts::AnyInputElf &file) const {
  return std::visit([](const auto &elf) { return print_line_table(*elf); }, file);
}

namespace {
// Print .debug_abbrev in the layout of GNU readelf --debug-dump=abbrev.
template <pepp::bts::ElfBits B, pepp::bts::ElfEndian E>
bool print_abbreviations(const pepp::bts::PackedElf<B, E> &elf) {
  pepp::bts::ByteCursor c{pepp::bts::section_bytes(elf, ".debug_abbrev")};
  if (c.remaining() == 0) return true;
  std::cout << "Contents of the .debug_abbrev section:\n\n";
  while (c.remaining() > 0) {
    const auto offset = c.offset;
    const auto table = pepp::bts::parse_abbreviations(c);
    if (!table) return report_read_failure("abbreviations", table.error());
    if (!table->empty()) std::cout << fmt::format("  Number TAG ({})\n", pepp::bts::alternate_form_hex(offset));
    for (const auto &[code, tag, children, attributes] : *table) {
      const bool has_children = children == pepp::bts::ChildrenDetermination::DW_CHILDREN_yes;
      std::cout << fmt::format("   {}      {}    [{}]\n", code, to_string(tag),
                               has_children ? "has children" : "no children");
      const auto print = [](const pepp::bts::AttributeSpecification &attribute) {
        std::cout << fmt::format("    {:<18} {}\n", to_string(attribute.name), to_string(attribute.form));
      };
      std::ranges::for_each(attributes, print);
      // GNU also prints the 0, 0 pair ending the attributes (Section 7.5.3).
      print({});
    }
  }
  std::cout << "\n";
  return true;
}
} // namespace

bool ReadElfTask::debug_abbrev(const pepp::bts::AnyInputElf &file) const {
  return std::visit([](const auto &elf) { return print_abbreviations(*elf); }, file);
}

namespace {
std::string_view pep_register_name(u64 number) {
  for (const auto &[reg, name] : pep::register_names)
    if (pep::dwarf_register_number(reg) == number) return name;
  return {};
}

// Numbers 0 to 31 are x0 to x31 ("DWARF Register Numbers" in the RISC-V ELF psABI).
std::string_view riscv_register_name(u64 number) {
  return number < riscv::ABINAMES.size() ? riscv::abiname(static_cast<u8>(number)) : std::string_view{};
}

pepp::bts::RegisterNameLookup register_name_lookup(pepp::bts::ElfMachineType machine) {
  using enum pepp::bts::ElfMachineType;
  switch (machine) {
  case EM_PEP8: [[fallthrough]];
  case EM_PEP9: [[fallthrough]];
  case EM_PEP10: return pep_register_name;
  case EM_RISCV: return riscv_register_name;
  default: return [](u64) { return std::string_view{}; };
  }
}

template <pepp::bts::ElfEndian E>
void print_unit_header(size_t offset, const pepp::bts::PackedCompileUnitHeader<E> &header) {
  using pepp::bts::alternate_form_hex;
  const auto type = pepp::bts::UnitTypes(header.unit_type);
  std::cout << fmt::format("  Compilation Unit @ offset {}:\n", alternate_form_hex(offset))
            << fmt::format("   Length:        {} (32-bit)\n", alternate_form_hex(header.unit_length))
            << fmt::format("   Version:       {}\n", u16(header.version))
            << fmt::format("   Unit Type:     {} ({:x})\n", to_string(type), header.unit_type)
            << fmt::format("   Abbrev Offset: {}\n", alternate_form_hex(header.debug_abbrev_offset))
            << fmt::format("   Pointer Size:  {}\n", header.address_size);
}

// Print consecutive one-byte null entries up to an offset, each ending a chain of siblings (Section 2.3).
void print_null_entries(u32 depth, u32 count, size_t end) {
  for (; count > 0; --count, --depth) std::cout << fmt::format(" <{}><{:x}>: Abbrev Number: 0\n", depth, end - count);
}

template <pepp::bts::ElfEndian E>
std::expected<void, std::string> print_entries(const pepp::bts::DebugInfoEntryReader<E> &unit, size_t unit_offset,
                                               pepp::bts::RegisterNameLookup register_name) {
  // Depth of the next entry if no null entry precedes it.
  u32 depth = 0;
  for (const auto &entry : unit) {
    if (!entry) return std::unexpected(entry.error());
    print_null_entries(depth, depth - entry->depth, entry->offset);
    std::cout << fmt::format(" <{}><{:x}>: Abbrev Number: {} ({})\n", entry->depth, entry->offset,
                             entry->abbreviation_code, to_string(entry->tag));
    for (const auto &attribute : entry->attributes)
      std::cout << fmt::format(
          "    <{:x}>   {:<18}: {}\n", attribute.offset, to_string(attribute.name),
          pepp::bts::attribute_string<E>(attribute, unit_offset, unit.address_size(), register_name));
    depth = entry->depth + (entry->has_children ? 1 : 0);
  }
  print_null_entries(depth, depth, unit.end_offset());
  return {};
}

// Print .debug_info in the layout of GNU readelf --debug-dump=info.
template <pepp::bts::ElfBits B, pepp::bts::ElfEndian E> bool print_debug_info(const pepp::bts::PackedElf<B, E> &elf) {
  const auto info = pepp::bts::section_bytes(elf, ".debug_info");
  if (info.empty()) return true;
  const pepp::bts::CompileUnitReader<E> units(info, pepp::bts::section_bytes(elf, ".debug_abbrev"));
  const auto register_name = register_name_lookup(pepp::bts::ElfMachineType(u16(elf.header.e_machine)));
  std::cout << "Contents of the .debug_info section:\n\n";
  for (size_t offset = 0; offset < info.size();) {
    const auto header = pepp::bts::parse_compile_unit_header<E>(info, offset);
    if (!header) return report_read_failure("debugging information", header.error());
    print_unit_header(offset, header->first);
    const auto unit = units.unit(offset);
    if (!unit) return report_read_failure("debugging information", unit.error());
    else if (const auto printed = print_entries(*unit, offset, register_name); !printed)
      return report_read_failure("debugging information", printed.error());
    offset = unit->end_offset();
  }
  std::cout << "\n";
  return true;
}
} // namespace

bool ReadElfTask::debug_info(const pepp::bts::AnyInputElf &file) const {
  return std::visit([](const auto &elf) { return print_debug_info(*elf); }, file);
}

namespace {
void print_frame_header(const pepp::bts::CallFrameEntry &entry) {
  const auto &cie = entry.cie;
  // GNU also pads the length to the size of an address.
  std::cout << fmt::format("\n{:08x} {:0{}x} ", entry.offset, entry.length, 2 * cie.address_size);
  if (const auto &fde = entry.fde) {
    std::cout << fmt::format("{0:08x} FDE cie={0:08x} pc={1}..{2}\n", fde->cie_pointer,
                             pepp::bts::address_string(fde->initial_location, cie.address_size),
                             pepp::bts::address_string(fde->initial_location + fde->address_range, cie.address_size));
  } else {
    std::cout << fmt::format("{:08x} CIE\n", pepp::bts::cie_id)
              << fmt::format("  Version:               {}\n", pepp::bts::cie_version)
              << "  Augmentation:          \"\"\n"
              << fmt::format("  Pointer Size:          {}\n", cie.address_size) << "  Segment Size:          0\n"
              << fmt::format("  Code alignment factor: {}\n", cie.code_alignment_factor)
              << fmt::format("  Data alignment factor: {}\n", cie.data_alignment_factor)
              << fmt::format("  Return address column: {}\n\n", cie.return_address_register);
  }
}

// Print .debug_frame in the layout of GNU readelf --debug-dump=frames.
template <pepp::bts::ElfBits B, pepp::bts::ElfEndian E> bool print_frames(const pepp::bts::PackedElf<B, E> &elf) {
  const auto frame = pepp::bts::section_bytes(elf, ".debug_frame");
  if (frame.empty()) return true;
  const auto register_name = register_name_lookup(pepp::bts::ElfMachineType(u16(elf.header.e_machine)));
  std::cout << "Contents of the .debug_frame section:\n\n";
  for (const auto &entry : pepp::bts::CallFrameReader<E>(frame)) {
    if (!entry) return report_read_failure("call frame information", entry.error());
    print_frame_header(*entry);
    const auto &cie = entry->cie;
    u64 location = entry->initial_location();
    for (const auto &instruction : pepp::bts::CallFrameInstructionReader<E>(entry->instructions(), cie.address_size)) {
      if (!instruction) return report_read_failure("call frame information", instruction.error());
      location = pepp::bts::next_location(*instruction, cie, location);
      const auto expression = pepp::bts::expression_string<E>(instruction->expression, cie.address_size, register_name);
      std::cout << "  " << call_frame_instruction_string(*instruction, cie, location, expression, register_name)
                << "\n";
    }
  }
  std::cout << "\n";
  return true;
}
} // namespace

bool ReadElfTask::debug_frames(const pepp::bts::AnyInputElf &file) const {
  return std::visit([](const auto &elf) { return print_frames(*elf); }, file);
}

namespace {
// Items contains strings that are either section indices or names.
// Call dump(name, bytes) for each section matching one of those strings
template <class Elf, class Dump>
bool for_selected_sections(const Elf &elf, const std::vector<std::string> &selected, Dump dump) {
  const auto count = elf.section_headers.size();
  bool ok = true;
  for (const auto &item : selected) {
    size_t index = 0;
    const auto [end, ec] = std::from_chars(item.data(), item.data() + item.size(), index);
    if (ec != std::errc{} || end != item.data() + item.size()) {
      bool found = false;
      for (u16 it = 1; it < count; ++it) {
        if (pepp::bts::section_name(elf, it) != item) continue;
        dump(item, pepp::bts::section_bytes(elf, it));
        found = true;
      }
      if (!found) std::cerr << "Section '" << item << "' was not dumped because it does not exist" << std::endl;
      ok &= found;
    } else if (index == 0 || index >= count) {
      std::cerr << "No such section index: " << index << std::endl;
      ok = false;
    } else dump(pepp::bts::section_name(elf, index), pepp::bts::section_bytes(elf, u16(index)));
  }
  return ok;
}

// Print each NUL-terminated string in data with its offset.
void dump_strings_helper(std::string_view name, bits::span<const u8> data) {
  if (data.empty()) {
    std::cerr << "Section '" << name << "' has no data to dump." << std::endl;
    return;
  }
  std::cout << "\nString dump of section '" << name << "':\n";
  bool found = false;
  for (size_t it = 0; it < data.size();) {
    if (data[it] == 0) {
      ++it;
      continue;
    }
    const auto start = it;
    while (it < data.size() && data[it] != 0) ++it;
    std::cout << fmt::format("  [{:>6x}]  {}\n", start,
                             std::string_view(reinterpret_cast<const char *>(data.data()) + start, it - start));
    found = true;
  }
  if (!found) std::cout << "  No strings found in this section.\n";
  std::cout << std::endl;
}
} // namespace

bool ReadElfTask::dump_strs(const pepp::bts::AnyInputElf &file) const {
  return std::visit([&](const auto &elf) { return for_selected_sections(*elf, _opts.dump_strs, dump_strings_helper); },
                    file);
}

// Must also update format placeholder(s) below
static constexpr int hex_bytes_per_row = 16;
static constexpr std::array<bits::SeparatorRule, 1> hex_rules = {
    {{.skipFirst = true, .separator = ' ', .modulus = hex_bytes_per_row / 4}}};
size_t print_one_hex_row(bits::span<const u8> data, size_t offset) {
  if (data.empty()) return 0;
  auto n = std::min<size_t>(hex_bytes_per_row, data.size());

  char hex_bytes[hex_bytes_per_row * 2 + 3];
  auto hex_bytes_span = bits::span<char>(hex_bytes);
  auto hex_end = bits::bytes_to_ascii_hex(hex_bytes_span, data.first(n), hex_rules);
  char ascii_bytes[hex_bytes_per_row];
  auto ascii_bytes_span = bits::span<char>(ascii_bytes);
  auto ascii_end = bits::bytes_to_printable_ascii(ascii_bytes_span, data.first(n), {});
  std::cout << fmt::format("  0x{:08x} {:35} {:16}", offset, std::string_view(hex_bytes, hex_end),
                           std::string_view(ascii_bytes, ascii_end))
            << std::endl;
  return n;
}

void dump_hex_helper(std::string_view name, bits::span<const u8> data) {
  std::cout << "Hex dump of section (" << name << ")" << std::endl;
  for (size_t it = 0; it < data.size(); it += hex_bytes_per_row) print_one_hex_row(data.subspan(it), it);
  std::cout << std::endl;
}

bool ReadElfTask::dump_hex(const pepp::bts::AnyInputElf &file) const {
  return std::visit([&](const auto &elf) { return for_selected_sections(*elf, _opts.dump_hex, dump_hex_helper); },
                    file);
}
