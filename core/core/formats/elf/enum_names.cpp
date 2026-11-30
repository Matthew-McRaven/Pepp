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
