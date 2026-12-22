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
#include <variant>
#include <vector>
#include "core/compile/ir_ssa/analysis/cfg.hpp"
#include "core/compile/ir_ssa/analysis/use_def_lists.hpp"
#include "core/compile/ir_ssa/function.hpp"
#include "core/ds/hashed_string_pool.hpp"
#include "core/integers.h"

namespace pepp::tc::ssa {

// An integer, or an address as a base plus a byte offset.
struct BaseOffset {
  // A byval parameter, the result of an Alloc or of a call returning an aggregate, a symbol, or nothing for an integer.
  std::variant<std::monostate, TmpID, bts::StringID> base;
  // The integer itself if there is no base. Sign-extended from the temporary's class.
  i64 offset = 0;
  // Returns true for an address, and false for an integer.
  bool has_base() const noexcept { return !std::holds_alternative<std::monostate>(base); }
  bool operator==(const BaseOffset &) const = default;
};

// Returns the base and offset of a constant, or nullopt if it is neither an integer nor a symbol's address.
std::optional<BaseOffset> constant_base_offset(const Function &fn, Ref ref);

// The base and offset of each temporary that needs neither a register nor a stack slot, since code can compute it again
// at each use. Such a temporary holds an integer, or the address of an Alloc, an aggregate call result, a byval
// argument or a symbol plus an offset. A byval argument must be on the stack, as in LLVM. Only a temporary with an
// integer class and one definition has an entry. Adding or removing a block, or changing instructions, parameters or a
// jump, invalidates the offsets.
class BaseOffsets {
public:
  // Callers must build both analyses from the function's current state.
  BaseOffsets(const Function &fn, const ControlFlowGraph &cfg, const UseDefLists &lists);

  // Returns null if the temporary has no known base and offset.
  const BaseOffset *find(TmpID tmp) const;

private:
  // Indexed by TmpID.
  std::vector<std::optional<BaseOffset>> _offsets;
};

} // namespace pepp::tc::ssa
