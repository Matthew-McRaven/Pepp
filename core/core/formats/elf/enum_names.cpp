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

#include "core/formats/elf/enum_names.hpp"
#include <fmt/format.h>
#include <utility>
#include "core/math/bitmanip/enums.hpp"

std::string pepp::bts::to_string(ElfClass value) {
  switch (value) {
  case ElfClass::ELFCLASSNONE: return "none";
  case ElfClass::ELFCLASS32: return "ELF32";
  case ElfClass::ELFCLASS64: return "ELF64";
  }
  return fmt::format("<unknown: {:x}>", bits::to_underlying(value));
}

std::string pepp::bts::to_string(ElfEncoding value) {
  switch (value) {
  case ElfEncoding::ELFDATANONE: return "none";
  case ElfEncoding::ELFDATA2LSB: return "little endian";
  case ElfEncoding::ELFDATA2MSB: return "big endian";
  }
  return fmt::format("<unknown: {:x}>", bits::to_underlying(value));
}

std::string pepp::bts::to_string(ElfABI value) {
  if (value == ElfABI::ELFOSABI_NONE) return "UNIX - System V";
  if (value == ElfABI::ELFOSABI_STANDALONE) return "Standalone App";
  return fmt::format("<unknown: {:x}>", bits::to_underlying(value));
}

std::string pepp::bts::to_string(ElfFileType value) {
  switch (value) {
  case ElfFileType::ET_NONE: return "NONE";
  case ElfFileType::ET_REL: return "REL";
  case ElfFileType::ET_EXEC: return "EXEC";
  case ElfFileType::ET_DYN: return "DYN";
  case ElfFileType::ET_CORE: return "CORE";
  default: return fmt::format("<unknown>: {:x}", bits::to_underlying(value));
  }
}

std::string pepp::bts::to_string(ElfMachineType value) {
  switch (value) {
  case ElfMachineType::EM_NONE: return "None";
  case ElfMachineType::EM_RISCV: return "RISC-V";
  case ElfMachineType::EM_PEP8: return "Pep/8";
  case ElfMachineType::EM_PEP9: return "Pep/9";
  case ElfMachineType::EM_PEP10: return "Pep/10";
  default: return fmt::format("<unknown>: {:x}", bits::to_underlying(value));
  }
}

std::string pepp::bts::to_string(SegmentType value) {
  switch (value) {
  case SegmentType::PT_NULL: return "NULL";
  case SegmentType::PT_LOAD: return "LOAD";
  case SegmentType::PT_DYNAMIC: return "DYNAMIC";
  case SegmentType::PT_INTERP: return "INTERP";
  case SegmentType::PT_NOTE: return "NOTE";
  case SegmentType::PT_SHLIB: return "SHLIB";
  case SegmentType::PT_PHDR: return "PHDR";
  case SegmentType::PT_TLS: return "TLS";
  case SegmentType::PT_GNU_EH_FRAME: return "GNU_EH_FRAME";
  case SegmentType::PT_GNU_STACK: return "GNU_STACK";
  case SegmentType::PT_GNU_RELRO: return "GNU_RELRO";
  case SegmentType::PT_GNU_PROPERTY: return "GNU_PROPERTY";
  case SegmentType::PT_OPENBSD_RANDOMIZE: return "OPENBSD_RANDOMIZE";
  case SegmentType::PT_ARM_EXIDX: return "EXIDX";
  case SegmentType::PT_RISCV_ATTRIBUTES: return "RISCV_ATTRIBUTES";
  }
  return fmt::format("<unknown>: {:x}", bits::to_underlying(value));
}

std::string pepp::bts::to_string(SectionTypes value, ElfMachineType machine) {
  using enum SectionTypes;
  // Section types common across all architectures.
  switch (value) {
  case SHT_NULL: return "NULL";
  case SHT_PROGBITS: return "PROGBITS";
  case SHT_SYMTAB: return "SYMTAB";
  case SHT_STRTAB: return "STRTAB";
  case SHT_RELA: return "RELA";
  case SHT_HASH: return "HASH";
  case SHT_DYNAMIC: return "DYNAMIC";
  case SHT_NOTE: return "NOTE";
  case SHT_NOBITS: return "NOBITS";
  case SHT_REL: return "REL";
  case SHT_SHLIB: return "SHLIB";
  case SHT_DYNSYM: return "DYNSYM";
  case SHT_INIT_ARRAY: return "INIT_ARRAY";
  case SHT_FINI_ARRAY: return "FINI_ARRAY";
  case SHT_PREINIT_ARRAY: return "PREINIT_ARRAY";
  case SHT_GROUP: return "GROUP";
  case SHT_SYMTAB_SHNDX: return "SYMTAB SECTION INDICES";
  case SHT_GNU_ATTRIBUTES: return "GNU_ATTRIBUTES";
  case SHT_GNU_HASH: return "GNU_HASH";
  case SHT_GNU_LIBLIST: return "GNU_LIBLIST";
  case SHT_CHECKSUM: return "CHECKSUM";
  case SHT_SUNW_move: return "SUNW_move";
  case SHT_SUNW_COMDAT: return "SUNW_COMDAT";
  case SHT_SUNW_syminfo: return "SUNW_syminfo";
  case SHT_GNU_verdef: return "VERDEF";
  case SHT_GNU_verneed: return "VERNEED";
  case SHT_GNU_versym: return "VERSYM";
  default: break;
  }
  // Recognized processor-specific section types.
  const auto raw = bits::to_underlying(value);
  if (machine == ElfMachineType::EM_RISCV && value == SHT_RISCV_ATTRIBUTES) return "RISCV_ATTRIBUTES";
  if (machine == ElfMachineType::EM_ARM) {
    if (value == SHT_ARM_EXIDX) return "ARM_EXIDX";
    if (value == SHT_ARM_PREEMPTMAP) return "ARM_PREEMPTMAP";
    if (value == SHT_ARM_ATTRIBUTES) return "ARM_ATTRIBUTES";
    if (value == SHT_ARM_DEBUGOVERLAY) return "ARM_DEBUGOVERLAY";
    if (value == SHT_ARM_OVERLAYSECTION) return "ARM_OVERLAYSECTION";
  }

  // Categorize based on containment in the PROC/OS/USER ranges if possible.
  if (raw >= bits::to_underlying(SHT_LOPROC) && raw <= bits::to_underlying(SHT_HIPROC))
    return fmt::format("LOPROC+{:#x}", raw - bits::to_underlying(SHT_LOPROC));
  if (raw >= bits::to_underlying(SHT_LOOS) && raw <= bits::to_underlying(SHT_HIOS))
    return fmt::format("LOOS+{:#x}", raw - bits::to_underlying(SHT_LOOS));
  if (raw >= bits::to_underlying(SHT_LOUSER)) return fmt::format("LOUSER+{:#x}", raw - bits::to_underlying(SHT_LOUSER));
  return fmt::format("<unknown>: {:x}", raw);
}

std::string pepp::bts::section_flags_string(SectionFlags flags) {
  using enum SectionFlags;
  static constexpr std::pair<SectionFlags, char> letters[] = {
      {SHF_WRITE, 'W'}, {SHF_ALLOC, 'A'},      {SHF_EXECINSTR, 'X'},        {SHF_MERGE, 'M'},
      {SHF_STRINGS, 'S'}, {SHF_INFO_LINK, 'I'}, {SHF_LINK_ORDER, 'L'},      {SHF_OS_NONCONFORMING, 'O'},
      {SHF_GROUP, 'G'}, {SHF_TLS, 'T'},        {SHF_COMPRESSED, 'C'},       {SHF_GNU_RETAIN, 'R'},
      {SHF_GNU_MBIND, 'D'}, {SHF_EXCLUDE, 'E'},
  };
  std::string ret;
  u64 rest = bits::to_underlying(flags);
  for (const auto &[flag, letter] : letters) {
    if ((rest & bits::to_underlying(flag)) == 0) continue;
    ret += letter;
    rest &= ~bits::to_underlying(flag);
  }
  // GNU groups the bits without a letter into OS-specific, processor-specific, and unknown.
  if (rest & bits::to_underlying(SHF_MASKOS)) ret += 'o';
  if (rest & bits::to_underlying(SHF_MASKPROC)) ret += 'p';
  if (rest & ~(bits::to_underlying(SHF_MASKOS) | bits::to_underlying(SHF_MASKPROC))) ret += 'x';
  return ret;
}

std::string pepp::bts::to_string(SymbolType value) {
  using enum SymbolType;
  switch (value) {
  case STT_NOTYPE: return "NOTYPE";
  case STT_OBJECT: return "OBJECT";
  case STT_FUNC: return "FUNC";
  case STT_SECTION: return "SECTION";
  case STT_FILE: return "FILE";
  case STT_COMMON: return "COMMON";
  case STT_TLS: return "TLS";
  default: break;
  }
  const auto raw = bits::to_underlying(value);
  if (raw >= bits::to_underlying(STT_LOPROC)) return fmt::format("<processor specific>: {}", raw);
  if (raw >= bits::to_underlying(STT_LOOS)) return fmt::format("<OS specific>: {}", raw);
  return fmt::format("<unknown>: {}", raw);
}

std::string pepp::bts::to_string(SymbolBinding value) {
  using enum SymbolBinding;
  switch (value) {
  case STB_LOCAL: return "LOCAL";
  case STB_GLOBAL: return "GLOBAL";
  case STB_WEAK: return "WEAK";
  default: break;
  }
  const auto raw = bits::to_underlying(value);
  if (raw >= bits::to_underlying(STB_LOPROC)) return fmt::format("<processor specific>: {}", raw);
  if (raw >= bits::to_underlying(STB_LOOS)) return fmt::format("<OS specific>: {}", raw);
  return fmt::format("<unknown>: {}", raw);
}

std::string pepp::bts::to_string(SymbolVisibility value) {
  switch (value) {
  case SymbolVisibility::STV_DEFAULT: return "DEFAULT";
  case SymbolVisibility::STV_INTERNAL: return "INTERNAL";
  case SymbolVisibility::STV_HIDDEN: return "HIDDEN";
  case SymbolVisibility::STV_PROTECTED: return "PROTECTED";
  }
  return fmt::format("<unknown>: {}", bits::to_underlying(value));
}

std::string pepp::bts::section_index_string(u16 index) {
  using enum SectionIndices;
  if (index == bits::to_underlying(SHN_UNDEF)) return "UND";
  if (index == bits::to_underlying(SHN_ABS)) return "ABS";
  if (index == bits::to_underlying(SHN_COMMON)) return "COM";
  if (index >= bits::to_underlying(SHN_LORESERVE)) return fmt::format("RSV[{:#06x}]", index);
  return std::to_string(index);
}

std::string pepp::bts::note_type_string(std::string_view owner, u32 type) {
  if (owner == "GNU") {
    switch (type) {
    case 1: return "NT_GNU_ABI_TAG (ABI version tag)";
    case 2: return "NT_GNU_HWCAP (DSO-supplied software HWCAP info)";
    case 3: return "NT_GNU_BUILD_ID (unique build ID bitstring)";
    case 4: return "NT_GNU_GOLD_VERSION (gold version)";
    case 5: return "NT_GNU_PROPERTY_TYPE_0";
    default: break;
    }
  } else if (type == 1) return "NT_VERSION (version)";
  else if (type == 2) return "NT_ARCH (architecture)";
  return fmt::format("Unknown note type: ({:#010x})", type);
}

std::string pepp::bts::relocation_type_string(u32 type, ElfMachineType machine) {
  switch (machine) {
  case ElfMachineType::EM_PEP10:
    switch (RelocationsPep(type)) {
      using enum RelocationsPep;
    case R_PEP10_NONE: return "R_PEP10_NONE";
    case R_PEP10_ABS16: return "R_PEP10_ABS16";
    case R_PEP10_ABS8: return "R_PEP10_ABS8";
    case R_PEP10_ABS32: return "R_PEP10_ABS32";
    }
    break;
  case ElfMachineType::EM_RISCV:
    switch (RelocationsRISCV(type)) {
      using enum RelocationsRISCV;
    case R_RISCV_NONE: return "R_RISCV_NONE";
    case R_RISCV_32: return "R_RISCV_32";
    case R_RISCV_64: return "R_RISCV_64";
    case R_RISCV_RELATIVE: return "R_RISCV_RELATIVE";
    case R_RISCV_COPY: return "R_RISCV_COPY";
    case R_RISCV_JUMP_SLOT: return "R_RISCV_JUMP_SLOT";
    case R_RISCV_TLS_DTPMOD32: return "R_RISCV_TLS_DTPMOD32";
    case R_RISCV_TLS_DTPMOD64: return "R_RISCV_TLS_DTPMOD64";
    case R_RISCV_TLS_DTPREL32: return "R_RISCV_TLS_DTPREL32";
    case R_RISCV_TLS_DTPREL64: return "R_RISCV_TLS_DTPREL64";
    case R_RISCV_TLS_TPREL32: return "R_RISCV_TLS_TPREL32";
    case R_RISCV_TLS_TPREL64: return "R_RISCV_TLS_TPREL64";
    case R_RISCV_TLSDESC: return "R_RISCV_TLSDESC";
    case R_RISCV_BRANCH: return "R_RISCV_BRANCH";
    case R_RISCV_JAL: return "R_RISCV_JAL";
    case R_RISCV_CALL: return "R_RISCV_CALL";
    case R_RISCV_CALL_PLT: return "R_RISCV_CALL_PLT";
    case R_RISCV_GOT_HI20: return "R_RISCV_GOT_HI20";
    case R_RISCV_TLS_GOT_HI20: return "R_RISCV_TLS_GOT_HI20";
    case R_RISCV_TLS_GD_HI20: return "R_RISCV_TLS_GD_HI20";
    case R_RISCV_PCREL_HI20: return "R_RISCV_PCREL_HI20";
    case R_RISCV_PCREL_LO12_I: return "R_RISCV_PCREL_LO12_I";
    case R_RISCV_PCREL_LO12_S: return "R_RISCV_PCREL_LO12_S";
    case R_RISCV_HI20: return "R_RISCV_HI20";
    case R_RISCV_LO12_I: return "R_RISCV_LO12_I";
    case R_RISCV_LO12_S: return "R_RISCV_LO12_S";
    case R_RISCV_TPREL_HI20: return "R_RISCV_TPREL_HI20";
    case R_RISCV_TPREL_LO12_I: return "R_RISCV_TPREL_LO12_I";
    case R_RISCV_TPREL_LO12_S: return "R_RISCV_TPREL_LO12_S";
    case R_RISCV_TPREL_ADD: return "R_RISCV_TPREL_ADD";
    case R_RISCV_ADD8: return "R_RISCV_ADD8";
    case R_RISCV_ADD16: return "R_RISCV_ADD16";
    case R_RISCV_ADD32: return "R_RISCV_ADD32";
    case R_RISCV_ADD64: return "R_RISCV_ADD64";
    case R_RISCV_SUB8: return "R_RISCV_SUB8";
    case R_RISCV_SUB16: return "R_RISCV_SUB16";
    case R_RISCV_SUB32: return "R_RISCV_SUB32";
    case R_RISCV_SUB64: return "R_RISCV_SUB64";
    case R_RISCV_ALIGN: return "R_RISCV_ALIGN";
    case R_RISCV_RVC_BRANCH: return "R_RISCV_RVC_BRANCH";
    case R_RISCV_RVC_JUMP: return "R_RISCV_RVC_JUMP";
    case R_RISCV_RELAX: return "R_RISCV_RELAX";
    case R_RISCV_SUB6: return "R_RISCV_SUB6";
    case R_RISCV_SET6: return "R_RISCV_SET6";
    case R_RISCV_SET8: return "R_RISCV_SET8";
    case R_RISCV_SET16: return "R_RISCV_SET16";
    case R_RISCV_SET32: return "R_RISCV_SET32";
    case R_RISCV_32_PCREL: return "R_RISCV_32_PCREL";
    case R_RISCV_IRELATIVE: return "R_RISCV_IRELATIVE";
    case R_RISCV_PLT32: return "R_RISCV_PLT32";
    case R_RISCV_SET_ULEB128: return "R_RISCV_SET_ULEB128";
    case R_RISCV_SUB_ULEB128: return "R_RISCV_SUB_ULEB128";
    case R_RISCV_TLSDESC_HI20: return "R_RISCV_TLSDESC_HI20";
    case R_RISCV_TLSDESC_LOAD_LO12: return "R_RISCV_TLSDESC_LOAD_LO12";
    case R_RISCV_TLSDESC_ADD_LO12: return "R_RISCV_TLSDESC_ADD_LO12";
    case R_RISCV_TLSDESC_CALL: return "R_RISCV_TLSDESC_CALL";
    }
    break;
  default: break;
  }
  return fmt::format("unrecognized: {:x}", type);
}
