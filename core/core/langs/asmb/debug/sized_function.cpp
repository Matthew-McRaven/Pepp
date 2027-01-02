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

#include "core/langs/asmb/debug/sized_function.hpp"
#include "core/compile/ir_machine/attr/symbol.hpp"
#include "core/compile/ir_machine/line/function.hpp"

std::vector<pepp::tc::asmb::detail::SizedFunction>
pepp::tc::asmb::detail::sized_functions(bits::span<MachineIR *const> program, const AddressTable &addrs) {
  std::vector<SizedFunction> ret;
  for (const auto *line : program) {
    if (line->type() != MachineFunction::TYPE) continue;
    SizedFunction function{.symbol = nullptr,
                           .size = 0,
                           .lines = line->children(),
                           .object_offsets = static_cast<const MachineFunction *>(line)->object_offsets,
                           .scopes = {}};
    // The object code of a macro instantiation is in its expansion.
    for_each_line(function.lines, [&](const MachineIR *child) {
      const auto *declaration = child->typed_attribute<SymbolDeclaration>();
      if (!function.symbol && declaration) function.symbol = declaration->entry;
      const auto it = addrs.find(child);
      if (it == addrs.cend() || it->second.size == 0) return;
      const u64 start = it->second.address, size = it->second.size;
      function.size += size;
      if (const auto *scope = child->typed_attribute<DebugScope>())
        function.scopes.emplace_back(scope->id, pepp::core::Interval<u64>(start, start + size - 1));
    });
    if (function.symbol) ret.push_back(std::move(function));
  }
  return ret;
}
