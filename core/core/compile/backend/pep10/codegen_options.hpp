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
#include "core/integers.h"
#include "core/math/bitmanip/enums.hpp"

namespace pepp::tc::backend::pep10 {

enum class CodeGenOptimizations : u8 {
  None = 0,
  ReorderBlocks = 1 << 0,
  RemoveRedundantLoads = 1 << 1,
  Peephole = 1 << 2,
};
consteval void is_bitflags(CodeGenOptimizations);

struct CodeGenOptions {
  std::size_t max_assignments = ralloc::default_max_assignments;
  // ReorderBlocks rotates loops. lower_function() ignores the other flags.
  CodeGenOptimizations optimizations = CodeGenOptimizations::None;
};

CodeGenOptions default_codegen_options(ssa::OptimizationLevel level);

} // namespace pepp::tc::backend::pep10
