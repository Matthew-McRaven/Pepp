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

#include <map>
#include <span>
#include <string>
#include <vector>
#include "core/formats/elf/packed_ops.hpp"
#include "core/formats/elf/riscv_attributes.hpp"
#include "core/link/diagnostics.hpp"
#include "core/link/file_name.hpp"
#include "core/link/symbol_resolution.hpp"

namespace pepp::link {

// The ABI and instruction set of a RISC-V file.
struct RISCVFileInfo {
  std::string name;
  u32 e_flags = 0;
  // Empty if the file lacks .riscv.attributes.
  bits::span<const u8> attributes;
};

// Returns the output's e_flags. Reports each file whose ABI differs from the first file's.
u32 merge_e_flags(Diagnostics &diagnostics, std::span<const RISCVFileInfo> files);
// Returns the output's attributes. Reports conflicts and unknown tags, and skips malformed sections.
std::map<u64, bts::RISCVAttributeValue> merge_riscv_attributes(Diagnostics &diagnostics,
                                                               std::span<const RISCVFileInfo> files);

template <bts::ElfBits B, bts::ElfEndian E>
std::vector<RISCVFileInfo> riscv_file_infos(const bts::PackedInputElfGroup<B, E> &group,
                                            std::span<const Liveness> files) {
  std::vector<RISCVFileInfo> ret;
  for (u32 id = 1; id <= group.size(); ++id) {
    if (files[id] != Liveness::Live) continue;
    const auto &elf = group.file(bts::ElfFileID(id));
    ret.push_back(
        {file_name(group, bts::ElfFileID(id)), elf.header.e_flags, bts::section_bytes(elf, ".riscv.attributes")});
  }
  return ret;
}

} // namespace pepp::link
