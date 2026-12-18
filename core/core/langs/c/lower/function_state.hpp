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

#include <string_view>
#include "core/compile/ssa/builder.hpp"
#include "core/compile/ssa/function.hpp"
#include "core/compile/ssa/module.hpp"
#include "core/langs/c/source_site.hpp"

namespace pepp::tc::c {

// A construct rejected by lowering for now.
struct Unimplemented {
  SourceSite site;
  // The text following "sorry, unimplemented: lowering " in the diagnostic, a view of a string literal.
  std::string_view construct;
};

struct FunctionState {
  FunctionState(ssa::Module &module, ssa::Function &fn) : module(module), builder(fn), current(builder.new_block({})) {}

  ssa::Module &module;
  ssa::Builder builder;
  // The block receiving instructions. A jump ending the block sets it to null.
  ssa::Block *current;
};

} // namespace pepp::tc::c
