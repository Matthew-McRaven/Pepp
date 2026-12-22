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
#include "core/compile/ir_ssa/pass_pipeline.hpp"
#include "core/langs/c/data_layout.hpp"

namespace pepp::tc::ssa {
namespace {

// Returns the passes rewriting each operation unsupported by the target's backend.
std::vector<Pass> legalization_passes(const c::DataLayout &target) {
  switch (target.arch) {
  case Architecture::PEP8: [[fallthrough]];
  case Architecture::PEP9: [[fallthrough]];
  case Architecture::PEP10: return {Pass::ExpandLibcalls, Pass::ExpandWideIntegers};
  default: return {};
  }
}

} // namespace

std::vector<Pass> optimization_passes(OptimizationLevel level) {
  if (level == OptimizationLevel::O0) return {Pass::BuildSSA};
  return {Pass::Promote, Pass::BuildSSA};
}

std::vector<Pass> default_pipeline(OptimizationLevel level, const c::DataLayout &target) {
  auto passes = optimization_passes(level);
  const auto legalization = legalization_passes(target);
  passes.insert(passes.end(), legalization.begin(), legalization.end());
  return passes;
}

} // namespace pepp::tc::ssa
