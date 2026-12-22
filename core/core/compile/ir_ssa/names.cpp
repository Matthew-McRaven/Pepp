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

#include "core/compile/ir_ssa/names.hpp"
#include <unordered_set>
#include "fmt/format.h"

namespace pepp::tc::ssa {

namespace {
// Returns the name, or a numbered variant if another name already took it, and records the result as taken. Appends a
// period and the first unused number to a repeated name. An empty name becomes the next unused number after the prefix
// (e.g., bb0).
std::string unique_name(std::string_view name, std::string_view prefix, u32 &next_number,
                        std::unordered_set<std::string> &taken) {
  std::string ret{name};
  for (u32 suffix = 1; ret.empty() || !taken.insert(ret).second;)
    ret = name.empty() ? fmt::format("{}{}", prefix, next_number++) : fmt::format("{}.{}", name, suffix++);
  return ret;
}
} // namespace

std::vector<std::string> tmp_names(const Function &fn, const Module &module) {
  std::vector<std::string> ret(fn.tmps.size());
  std::unordered_set<std::string> taken;
  u32 next_number = 0;
  const auto add = [&](TmpID id) {
    if (fn.is_valid(Ref::tmp(id)) && ret[id.value].empty())
      ret[id.value] = unique_name(module.names.text(fn.tmps[id.value].name), "", next_number, taken);
  };
  for (const Block *block : fn.blocks) {
    for (const TmpID param : block->params) add(param);
    for (const Ins &ins : block->ins)
      if (ins.to) add(ins.to.tmp_id());
  }
  for (u32 id = 1; id < fn.tmps.size(); ++id) add(TmpID{id});
  return ret;
}

std::vector<std::string> block_names(const Function &fn, const Module &module) {
  std::vector<std::string> ret;
  std::unordered_set<std::string> taken;
  u32 next_number = 0;
  for (const Block *block : fn.blocks)
    ret.push_back(unique_name(module.names.text(block->name), "bb", next_number, taken));
  return ret;
}

std::string_view NameState::tmp(TmpID id) {
  if (_tmps.empty()) _tmps = tmp_names(_fn, _module);
  return _tmps[id.value];
}

std::string_view NameState::block(const Block *target) {
  if (!_fn.is_valid(target)) return {};
  if (_blocks.empty()) _blocks = block_names(_fn, _module);
  return _blocks[target->id];
}

} // namespace pepp::tc::ssa
