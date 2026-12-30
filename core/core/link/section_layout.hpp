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
#include <functional>
#include <optional>
#include <span>
#include <string_view>
#include <vector>
#include "core/langs/ldscript/ir.hpp"
#include "core/link/diagnostics.hpp"
#include "core/link/section_placements.hpp"

namespace pepp::link {

// Pepp's own rule fixes SIZEOF_HEADERS at one page, so the number of program headers changes no address.
inline constexpr u64 reserved_header_size = 0x1000;

// Returns the output section descriptions of sections, indexed by OutputSectionID. Index 0 is null. Inserting into
// sections.commands invalidates the result.
std::vector<tc::ldscript::OutputSectionDescription *> output_sections(tc::ldscript::Sections &sections);

// The part of an input section's header read by layout.
struct SectionExtent {
  u64 size = 0;
  u64 alignment = 1;
};

// Assign an address and size to each output section of sections, and an offset to each of its members.
// SIZEOF of a section laid out earlier in this pass reads its size. Any other SIZEOF reads initial_sizes.
// Both the return value and initial_sizes are indexed by OutputSectionID.
// Expressions read symbols through absolute_symbol, which may be empty.
std::vector<u64> lay_out_pass(Diagnostics &diagnostics, SectionPlacements &placements,
                              const std::function<SectionExtent(InputElfSectionHandle)> &extent_of,
                              const std::function<std::optional<u64>(std::string_view)> &absolute_symbol,
                              u64 max_page_size, tc::ldscript::Sections &sections, std::span<const u64> initial_sizes);

// Lay out sections in two passes, allowing SIZEOF/ADDR to be used in address expressions.
void lay_out_sections(Diagnostics &diagnostics, SectionPlacements &placements,
                      const std::function<SectionExtent(InputElfSectionHandle)> &extent_of,
                      const std::function<std::optional<u64>(std::string_view)> &absolute_symbol, u64 max_page_size,
                      tc::ldscript::Sections &sections);

// For each output section, ensure that it fits in the machine's address space and does not overlap any other section.
void check_section_addresses(Diagnostics &diagnostics, const tc::ldscript::Sections &sections,
                             u8 address_bits);

template <ElfBits B, ElfEndian E>
void lay_out_sections(Diagnostics &diagnostics, const bts::PackedInputElfGroup<B, E> &group,
                      SectionPlacements &placements, tc::ldscript::Sections &sections,
                      const std::function<std::optional<u64>(std::string_view)> &absolute_symbol = {},
                      u64 max_page_size = 1) {
  const auto extent_of = [&group](InputElfSectionHandle handle) -> SectionExtent {
    const auto &header = group.file(handle.file).section_headers[handle.index];
    const u64 alignment = bts::word<B>(header.sh_addralign);
    return {bts::word<B>(header.sh_size), alignment == 0 ? 1 : alignment};
  };
  lay_out_sections(diagnostics, placements, extent_of, absolute_symbol, max_page_size, sections);
}
} // namespace pepp::link
