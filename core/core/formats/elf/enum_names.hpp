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
#include <string>
#include <string_view>
#include "core/formats/elf/enums_eheader.hpp"
#include "core/formats/elf/enums_sections.hpp"
#include "core/formats/elf/enums_segments.hpp"

namespace pepp::bts {
// Human-readable names for ELF values. Unknown values returned as <unknown: hex>.
std::string to_string(ElfClass value);
std::string to_string(ElfEncoding value);
std::string to_string(ElfABI value);
std::string to_string(ElfFileType value);
std::string to_string(ElfMachineType value);
std::string to_string(SegmentType value);
// Processor-specific section types need the machine type.
std::string to_string(SectionTypes value, ElfMachineType machine);
// The single-letter flags, formatted in the same order as readelf -S.
std::string section_flags_string(SectionFlags flags);
std::string to_string(SymbolType value);
std::string to_string(SymbolBinding value);
std::string to_string(SymbolVisibility value);
// UND, ABS, COM, or the decimal index, as in the Ndx column of readelf -s.
std::string section_index_string(u16 index);
// The Description column of readelf -n. GNU notes get per-type descriptions. Other owners get NT_VERSION and NT_ARCH.
std::string note_type_string(std::string_view owner, u32 type);
// Relocation types depend on the machine.
std::string relocation_type_string(u32 type, ElfMachineType machine);
} // namespace pepp::bts
