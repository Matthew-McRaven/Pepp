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

#include "core/compile/backend/pep10/codegen_options.hpp"

namespace pepp::tc::backend::pep10 {

CodeGenOptions default_codegen_options(ssa::OptimizationLevel level) {
  using namespace bits;
  using enum CodeGenOptimizations;
  // A lower assignment limit compiles faster to larger code.
  if (level == ssa::OptimizationLevel::O0) return {.max_assignments = 100};
  CodeGenOptions ret{.optimizations = ReorderBlocks | RemoveRedundantLoads | Peephole};
  if (level == ssa::OptimizationLevel::O1) ret.max_assignments = 1000;
  return ret;
}

} // namespace pepp::tc::backend::pep10
