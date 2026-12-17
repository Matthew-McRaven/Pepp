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

#include "core/compile/ssa/analysis/liveness.hpp"
#include <algorithm>
#include <ranges>
#include <utility>

namespace pepp::tc::ssa {
namespace {
// Returns the count for the temporary's register class.
u32 &count_of(const Function &fn, std::size_t tmp, RegisterPressure &pressure) {
  return is_floating(fn.tmps[tmp].cls) ? pressure.floating : pressure.integer;
}

// Adds a temporary to the live set and counts it. Ignores constants, call sites and the null Ref.
void add_use(const Function &fn, Ref ref, DynamicBitset &live, RegisterPressure &pressure) {
  if (ref.kind != RefKind::Tmp || !ref || live.test(ref.index)) return;
  live.set(ref.index);
  ++count_of(fn, ref.index, pressure);
}
} // namespace

Liveness::Liveness(const Function &fn, const ControlFlowGraph &cfg)
    : _blocks(fn.blocks.size(), {DynamicBitset(fn.tmps.size()), DynamicBitset(fn.tmps.size()), {}}) {
  bool changed;
  do {
    changed = false;
    for (const Block *block : cfg.rpo | std::views::reverse) {
      LivenessBlockInfo &info = _blocks[block->id];
      const DynamicBitset previous = info.out;
      // A jump reads its arguments, and the target block defines its parameters.
      for (const BlockCall &target : block->jump.successors()) {
        DynamicBitset edge = _blocks[target.block->id].in;
        for (const TmpID param : target.block->params) edge.reset(param.value);
        for (const Ref arg : target.args)
          if (arg.kind == RefKind::Tmp && arg) edge.set(arg.index);
        info.out |= edge;
      }
      changed |= info.out != previous;

      DynamicBitset live = info.out;
      RegisterPressure pressure;
      for (const std::size_t tmp : live.set_bits()) ++count_of(fn, tmp, pressure);
      add_use(fn, block->jump.arg, live, pressure);
      RegisterPressure max = pressure;
      for (const Ins &ins : block->ins | std::views::reverse) {
        if (ins.to && live.test(ins.to.index)) {
          live.reset(ins.to.index);
          --count_of(fn, ins.to.index, pressure);
        }
        for (const Ref arg : ins.args) {
          if (arg.kind == RefKind::Call)
            for (const Ref passed : fn.calls[arg.index].args) add_use(fn, passed, live, pressure);
          else add_use(fn, arg, live, pressure);
        }
        max.integer = std::max(max.integer, pressure.integer);
        max.floating = std::max(max.floating, pressure.floating);
      }
      info.in = std::move(live);
      info.pressure = max;
    }
  } while (changed);
}

const DynamicBitset &Liveness::live_in(const Block *block) const { return _blocks.at(block->id).in; }

const DynamicBitset &Liveness::live_out(const Block *block) const { return _blocks.at(block->id).out; }

RegisterPressure Liveness::max_pressure(const Block *block) const { return _blocks.at(block->id).pressure; }

} // namespace pepp::tc::ssa
