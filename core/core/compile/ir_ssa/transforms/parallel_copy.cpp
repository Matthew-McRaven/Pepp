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

#include "core/compile/ir_ssa/transforms/parallel_copy.hpp"
#include <algorithm>
#include "core/compile/ir_ssa/builder.hpp"

namespace pepp::tc::ssa {
namespace {

// Returns a copy from each argument to its parameter, in parameter order. Omits copies of a temporary to itself.
std::vector<Ins> collect_copies(const Function &fn, std::span<const TmpID> params, std::span<const Ref> args) {
  std::vector<Ins> ret;
  for (std::size_t i = 0; i < params.size(); ++i) {
    const Ref to = Ref::tmp(params[i]);
    if (args[i] != to) ret.push_back({Op::Copy, fn.tmps[params[i].value].cls, to, {args[i]}});
  }
  return ret;
}

// Returns a copy of the temporary to a new one. Changes each pending copy that reads the old temporary to read the new.
Ins copy_to_scratch(Function &fn, std::span<Ins> pending, Ref tmp) {
  const ValueClass cls = fn.tmps[tmp.index].cls;
  const Ref scratch = Builder(fn).new_tmp(cls);
  for (Ins &copy : pending)
    if (copy.args[0] == tmp) copy.args[0] = scratch;
  return {Op::Copy, cls, scratch, {tmp}};
}

} // namespace

std::vector<Ins> sequence_copies(Function &fn, std::span<const TmpID> params, std::span<const Ref> args) {
  std::vector<Ins> pending = collect_copies(fn, params, args);
  std::vector<Ins> ret;
  const auto is_blocked = [&](const Ins &copy) {
    return std::ranges::contains(pending, copy.to, [](const Ins &other) { return other.args[0]; });
  };
  while (!pending.empty()) {
    const auto ready = std::ranges::find_if_not(pending, is_blocked);
    if (ready != pending.end()) {
      ret.push_back(*ready);
      pending.erase(ready);
    } else {
      // Every pending copy is on a cycle, so break one.
      ret.push_back(copy_to_scratch(fn, pending, pending.front().to));
    }
  }
  return ret;
}

} // namespace pepp::tc::ssa
