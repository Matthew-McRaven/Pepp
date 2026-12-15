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

#include <span>
#include "core/compile/ssa/ref.hpp"
#include "core/compile/ssa/value_class.hpp"

namespace pepp::tc::ssa {

struct Block;

// An incoming value of a phi, paired with its predecessor block.
struct PhiArg {
  Ref value;
  Block *from = nullptr;
};

// A choice among values, one for each predecessor block, at the head of a block.
struct Phi {
  TmpID to;
  ValueClass cls;
  std::span<PhiArg> args;
};

} // namespace pepp::tc::ssa
