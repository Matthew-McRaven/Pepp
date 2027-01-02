/*
 * Copyright (c) 2023-2026 J. Stanley Warford, Matthew McRaven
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
#include "core/formats/elf/enums_sections.hpp"
#include "core/integers.h"

namespace pepp::core::symbol {
class Entry;
}

namespace pepp::tc::asmb {
// Returns a field of an ELF symbol. An alias without its own .type or .size takes its target's.
bts::SymbolType elf_type_of(const core::symbol::Entry &entry) noexcept;
u64 elf_size_of(const core::symbol::Entry &entry) noexcept;
u64 elf_value_of(const core::symbol::Entry &entry) noexcept;
// Returns a section header index, or SHN_UNDEF, SHN_ABS or SHN_COMMON.
u16 elf_section_of(const core::symbol::Entry &entry) noexcept;
// Returns true if the symbol has Local binding and a ".L" prefix.
bool is_local_label(const core::symbol::Entry &entry) noexcept;
} // namespace pepp::tc::asmb
