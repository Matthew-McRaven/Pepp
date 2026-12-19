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

#include "core/compile/ssa/module.hpp"

namespace pepp::tc::ssa {

// Replaces each integer multiplication, division, remainder and shift by a non-constant count with a call to the
// compiler-rt function of its width (e.g., __mulhi3 for i16, __udivsi3 for i32, __ashldi3 for i64), because the inline
// code is larger than the call. A multiplication by a power of two becomes a left shift by a constant instead. Declares
// each callee that the module neither declares nor defines, and keeps each instruction's result and location. Callers
// must not run it on the compiler-rt functions themselves.
void expand_libcalls(Module &module);

} // namespace pepp::tc::ssa
