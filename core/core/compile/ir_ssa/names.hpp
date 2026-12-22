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
#include <vector>
#include "core/compile/ir_ssa/module.hpp"

namespace pepp::tc::ssa {

// Returns a unique name for each temporary, indexed by TmpID. Numbers unnamed parameters and results in block order,
// then temporaries without a definition.
std::vector<std::string> tmp_names(const Function &fn, const Module &module);
// Returns a unique label for each block, indexed by Block::id. Gives an unnamed block bbN (e.g., bb0).
std::vector<std::string> block_names(const Function &fn, const Module &module);

// The printed names of a function's temporaries and blocks, computed lazily, since most functions report no error.
class NameState {
public:
  NameState(const Function &fn, const Module &module) : _fn(fn), _module(module) {}
  // Returns the temporary's name without its sigil. Callers must pass a temporary that Function::is_valid() accepts.
  std::string_view tmp(TmpID id);
  // Returns the label without its sigil, or an empty view if the block is not placed in the function.
  std::string_view block(const Block *target);

private:
  const Function &_fn;
  const Module &_module;
  std::vector<std::string> _tmps;
  std::vector<std::string> _blocks;
};

} // namespace pepp::tc::ssa
