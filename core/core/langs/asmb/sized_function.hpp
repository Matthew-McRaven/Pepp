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
#include <optional>
#include <utility>
#include <vector>
#include "core/compile/ir_machine/attr/debug_scope.hpp"
#include "core/compile/ir_machine/attr/symbol.hpp"
#include "core/compile/ir_machine/line/function.hpp"
#include "core/integers.h"
#include "core/langs/asmb/ir_program.hpp"
#include "core/math/bitmanip/span.hpp"
#include "core/math/geom/interval.hpp"

namespace pepp::core::symbol {
class Entry;
}

namespace pepp::tc::asmb {
namespace detail {
// The debugging information of one MachineFunction.
struct SizedFunction {
  // The first symbol declared in the function.
  const pepp::core::symbol::Entry *symbol;
  // In bytes.
  u64 size;
  bits::span<MachineIR *const> lines;
  bits::span<const std::optional<i32>> object_offsets;
  // In address order. Omits lines of unknown scope.
  std::vector<std::pair<support::DebugScopeID, pepp::core::Interval<u64>>> scopes;
};

// Returns each MachineFunction that declares a symbol.
template <typename Address>
std::vector<SizedFunction> sized_functions(bits::span<MachineIR *const> program,
                                           const IRMemoryAddressTable<Address> &addrs) {
  std::vector<SizedFunction> ret;
  for (const auto *line : program) {
    if (line->type() != MachineFunction::TYPE) continue;
    SizedFunction function{.symbol = nullptr,
                           .size = 0,
                           .lines = line->children(),
                           .object_offsets = static_cast<const MachineFunction *>(line)->object_offsets,
                           .scopes = {}};
    for (auto *child : function.lines) {
      const auto *declaration = child->template typed_attribute<SymbolDeclaration>();
      if (!function.symbol && declaration) function.symbol = declaration->entry;
      const auto it = addrs.find(child);
      if (it == addrs.cend() || it->second.size == 0) continue;
      const u64 start = it->second.address, size = it->second.size;
      function.size += size;
      if (const auto *scope = child->template typed_attribute<DebugScope>())
        function.scopes.emplace_back(scope->id, pepp::core::Interval<u64>(start, start + size - 1));
    }
    if (function.symbol) ret.push_back(std::move(function));
  }
  return ret;
}
} // namespace detail

} // namespace pepp::tc::asmb
