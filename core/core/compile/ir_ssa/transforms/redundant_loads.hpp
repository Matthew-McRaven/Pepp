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
 *
 * Portions of this file are derived from QBE under the MIT License.
 *
 * (c) 2015-2026 Quentin Carbonneaux <quentin@c9x.me>
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */
#pragma once

#include <string_view>
#include "core/compile/ir_ssa/analysis/il_counters.hpp"
#include "core/compile/ir_ssa/function.hpp"
#include "core/langs/c/data_layout.hpp"

namespace pepp::tc::ssa {

class PassContext;

enum class RedundantLoadsCounter : u32 {
  LoadsReplaced = first_pass_counter,
  BlockParamsInserted,
  LoadsInserted,
  Count,
};

// Returns the name of a RedundantLoadsCounter, or an empty view for any other index.
std::string_view redundant_loads_counter_name(u32 index) noexcept;

// Replaces a load with a copy, ext or bitcast of the value at its location, if every path to the load yields a value
// and one operation converts them all. A store or another load makes a value available only if it accesses exactly the
// bytes of the load. At a blit writing all of those bytes, searches for the value of the source instead, but not past a
// block with several incoming edges. Adds block parameters to join differing values. If some path yields no value, may
// insert a load on the path, at the end of a block which always continues to the replaced load and has a lower loop
// weight than that load's block. Adds and removes no block. Keeps every volatile load, and reuses no value from a
// volatile access. Callers must pass a function in SSA form which verify() accepts, and the pass preserves both
// properties. If given a context, counts the replaced loads, the inserted loads and the added parameters.
void eliminate_redundant_loads(Function &fn, const c::DataLayout &layout, PassContext *context = nullptr);

} // namespace pepp::tc::ssa
