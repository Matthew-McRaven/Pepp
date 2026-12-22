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
#include "core/compile/ir_ssa/analysis/il_counters.hpp"
#include "core/compile/ir_ssa/module.hpp"

namespace pepp::tc::ssa {

class PassContext;

enum class WideIntegerCounter : u32 {
  TmpsSplit = first_pass_counter,
  InstructionsSplit,
  Count,
};

// Returns the name of a WideIntegerCounter, or an empty view for any other index.
std::string_view wide_integer_counter_name(u32 index) noexcept;

// The size of each word holding part of a split integer.
inline constexpr u32 word_bytes = 2;
// Returns the number of words holding an integer of the class.
constexpr u8 word_count(ValueClass cls) noexcept { return static_cast<u8>(size_of(cls) / word_bytes); }

// Splits each i32 and i64 temporary into 16-bit words, high word first as in memory, so that a backend needs no
// integer wider than i16. Block parameters, arguments and constants split the same way. A function or call that takes
// a wide integer takes its words, and one that returns a wide integer takes a leading pointer to a slot for the result
// and returns nothing. Throws std::runtime_error for an operation it cannot split, and leaves the function partly
// rewritten. Those are floating-point conversions, a switch on a wide value, and multiplication, division, remainder
// and a shift by a variable, which expand_libcalls() must have replaced with calls. Callers must pass functions in
// which no instruction writes a temporary that it reads. If given a context, counts the temporaries split and the
// instructions rewritten as word operations. The instruction count excludes calls.
void expand_wide_integers(Module &module, PassContext *context = nullptr);

} // namespace pepp::tc::ssa
