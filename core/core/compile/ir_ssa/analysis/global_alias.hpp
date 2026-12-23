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

#include <unordered_map>
#include "core/compile/ir_ssa/module.hpp"

namespace pepp::tc::ssa {

// The internal data of a Module, for comparing memory locations, after LLVM's GlobalsAA. Changing the data
// definitions, or letting another address escape through a function, invalidates the analysis.
class GlobalAliasAnalysis {
public:
  explicit GlobalAliasAnalysis(const Module &module);

  // Returns true if the Module defines the symbol as data with internal linkage.
  bool is_internal_data(bts::StringID symbol) const;
  // Returns false if the symbol is internal data and no function or initializer lets its address escape. Otherwise
  // returns true.
  bool address_escapes(bts::StringID symbol) const;

private:
  // Maps the name of each internal data definition to whether its address escapes.
  std::unordered_map<bts::StringID, bool, handle_hash<bts::StringID>> _internal_data;
};

} // namespace pepp::tc::ssa
