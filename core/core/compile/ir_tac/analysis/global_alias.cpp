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

#include "core/compile/ir_tac/analysis/global_alias.hpp"
#include "core/compile/ir_tac/analysis/alias_analysis.hpp"
#include "core/compile/ir_tac/traversal.hpp"

namespace pepp::tc::tac {

GlobalAliasAnalysis::GlobalAliasAnalysis(const Module &module) {
  for (const DataDefinition &definition : module.data)
    if (definition.linkage == Linkage::Internal) _internal_data.emplace(definition.name, false);

  const auto mark_escaped = [&](bts::StringID symbol) {
    if (const auto found = _internal_data.find(symbol); found != _internal_data.end()) found->second = true;
  };
  for (const auto &fn : module.functions) {
    const ControlFlowGraph cfg(*fn);
    const BaseOffsets offsets(*fn, cfg, UseDefLists(*fn));
    for_each_escaping_address(*fn, offsets, [&](const BaseOffset &address) {
      if (const bts::StringID symbol = base_symbol(address)) mark_escaped(symbol);
    });
  }
  for_each_address_use(module.data, mark_escaped);
}

bool GlobalAliasAnalysis::is_internal_data(bts::StringID symbol) const { return _internal_data.contains(symbol); }

bool GlobalAliasAnalysis::address_escapes(bts::StringID symbol) const {
  const auto found = _internal_data.find(symbol);
  return found == _internal_data.end() || found->second;
}

} // namespace pepp::tc::tac
