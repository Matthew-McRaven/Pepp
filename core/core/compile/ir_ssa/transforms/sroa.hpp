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

#include "core/compile/ir_ssa/analysis/il_counters.hpp"
#include "core/compile/ir_ssa/function.hpp"
#include "core/langs/c/data_layout.hpp"

namespace pepp::tc::ssa {

class PassContext;

enum class SroaCounter : u32 {
  SlotsSplit = first_pass_counter,
  BlitsSplit,
  Count,
};

inline constexpr auto sroa_counter_names = pass_counter_names<SroaCounter>("slots_split", "blits_split");

// Splits each unescaped local alloc accessed at fixed, disjoint byte ranges into one slot per range, after LLVM's SROA,
// and replaces a blit of it by loads, stores and smaller blits. Turns a load of a never-stored range into undef. Leaves
// a local accessed only by loads and stores of its own address, since promote takes it and reports one never stored.
void sroa(Function &fn, const c::DataLayout &layout, PassContext *context = nullptr);

} // namespace pepp::tc::ssa
