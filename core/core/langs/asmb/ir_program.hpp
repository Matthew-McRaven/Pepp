/*
 * Copyright (c) 2025-2026 J. Stanley Warford, Matthew McRaven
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
#include <span>
#include <string>
#include <vector>
#include "core/compile/ir_machine/line/base.hpp"
#include "core/compile/ir_machine/section_flags.hpp"
#include "core/integers.h"
#include "flat/flat_map.hpp"

namespace pepp::tc::asmb {
struct SectionDescriptor {
  std::string name;
  SectionFlags flags;
  u32 alignment = 1;
  // The section's size. A Z section writes none of these bytes to the ELF file.
  u32 byte_count = 0;
  // ELF section index of the first output section, after the null entry and .shstrtab.
  static constexpr u16 section_base_index = 2;
  u16 section_index = section_base_index;
};

// A section of an assembly, holding its lines in program order.
struct Section {
  SectionDescriptor descriptor;
  std::vector<MachineIR *> lines;
};

// Assigning addresses should be O(1) and incur O(1) memory allocations.
// A pre-sized vector (essentially an arena allocator) is a natural container.
// A flat_map is a container adaptor which presents a map api over a different ordered container, but you still get a
// convenient O(lgn) find without lots of evil stl magic.
template <typename Address> using IRMemoryAddressPair = std::pair<const MachineIR *, Address>;
namespace detail {
// Only compare based on the address of ir::MachineIR *, ignoring ir::attr::Address.
// We already have a guarentee that all IR are unique.
template <typename Address> struct IRComparator {
  bool operator()(const IRMemoryAddressPair<Address> &lhs, const IRMemoryAddressPair<Address> &rhs) const {
    return lhs.first < rhs.first;
  }
  bool operator()(MachineIR *const lhs, MachineIR *const &rhs) const { return lhs < rhs; }
  bool operator()(const MachineIR *const lhs, const MachineIR *const &rhs) const { return lhs < rhs; }
};
} // namespace detail
template <typename Address>
using IRMemoryAddressTable = fc::flat_map<std::vector<IRMemoryAddressPair<Address>>, detail::IRComparator<Address>>;

// Replace each function node with its lines.
std::vector<MachineIR *> flatten_functions(std::span<MachineIR *const> program);
// Returns the lines printed by format_source(), in order. Omits hidden lines and function nodes.
std::vector<MachineIR *> formatted_lines(std::span<MachineIR *const> program);
} // namespace pepp::tc::asmb
