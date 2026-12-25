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

#include <cstddef>
#include "core/compile/ir_ssa/pass_pipeline.hpp"
#include "core/compile/ralloc/register_assignment.hpp"

namespace pepp::tc::backend::pep10 {

struct CodeGenOptions {
  std::size_t max_assignments = ralloc::default_max_assignments;
  // True to rotate loops.
  bool reorder_blocks = false;
  // lower_function() ignores the options below.
  bool remove_redundant_loads = false;
  bool peephole = false;
};

CodeGenOptions default_codegen_options(ssa::OptimizationLevel level);

} // namespace pepp::tc::backend::pep10
