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
#include <variant>
#include <vector>
#include "core/formats/dwarf/abbrev.hpp"
#include "core/formats/dwarf/die_tree.hpp"
#include "core/formats/dwarf/rnglists.hpp"
#include "core/formats/dwarf/sections.hpp"
#include "core/formats/elf/packed_ops.hpp"
#include "core/integers.h"

namespace pepp::bts {
namespace detail {
// Write the tree's range lists into one table of .debug_rnglists, and replace each by its offset.
template <ElfBits B, ElfEndian E> void write_range_lists(DwarfOutput<B, E> &out, DebugInfoTree &tree) {
  std::vector<DebugInfoTree::Value *> lists;
  for (auto &entry : tree.entries())
    for (auto &attribute : entry.attributes)
      if (std::holds_alternative<RangeList>(attribute.value)) lists.push_back(&attribute.value);
  if (lists.empty()) return;

  RangeListWriter<E> writer(out.rnglists.data, out.target.address_size);
  for (auto *value : lists) {
    const auto list = std::get<RangeList>(*value);
    *value = SectionOffset{out.rnglists.name, writer.list_offset()};
    for (const auto &range : list.ranges)
      out.rnglists.relocations.push_back(
          {.offset = writer.start_length(range.lower(), range.upper() - range.lower() + 1),
           .section = list.section,
           .addend = range.lower(),
           .type = out.target.address_relocation});
    writer.end_list();
  }
  writer.finish();
}
} // namespace detail

// Write the tree as a compilation unit, with its range lists and abbreviations. Callers must relocate() afterwards.
template <ElfBits B, ElfEndian E> void write_compile_unit(DwarfOutput<B, E> &out, DebugInfoTree tree) {
  detail::write_range_lists(out, tree);

  const AbbreviationSet abbreviations(tree);
  const auto abbrev_offset = write_abbreviations(out.abbrev.data, abbreviations.abbreviations());
  const auto fields = write_compile_unit<E>(out.info.data, tree, abbreviations, out.target.address_size,
                                            static_cast<u32>(abbrev_offset));
  auto &relocations = out.info.relocations;
  relocations.push_back({.offset = fields.abbrev_offset_field,
                         .section = out.abbrev.index,
                         .addend = abbrev_offset,
                         .type = out.target.offset_relocation});
  for (const auto &[offset, value] : fields.section_offsets)
    relocations.push_back({.offset = offset,
                           .section = find_named_section(out.file, value.section),
                           .addend = value.offset,
                           .type = out.target.offset_relocation});
  for (const auto &[offset, value] : fields.addresses)
    relocations.push_back(
        {.offset = offset, .section = value.section, .addend = value.offset, .type = out.target.address_relocation});
}

} // namespace pepp::bts
