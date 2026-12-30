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

#include "core/compile/ir_tac/analysis/use_def_lists.hpp"
#include <utility>
#include "core/compile/ir_tac/traversal.hpp"

namespace pepp::tc::tac {

UseDefLists::UseDefLists(const Function &fn) : _defs(fn.tmps.size()) {
  std::vector<std::pair<u32, Use>> edges;
  for (const Block *block : fn.blocks) {
    const auto define = [&](u32 tmp, const Ins *ins) {
      DefInfo &info = _defs.at(tmp);
      ++info.count;
      info.block = block;
      info.ins = ins;
    };
    const auto add_use = [&](Ref ref, UseKind kind, u32 index) {
      if (ref.is_tmp()) edges.emplace_back(ref.index, Use{kind, {block, index}});
    };

    for (const TmpID param : block->params) define(param.value, nullptr);
    const auto terminator_index = static_cast<u32>(block->ins.size());
    for (u32 i = 0; i < terminator_index; ++i) {
      const Ins &ins = block->ins[i];
      if (ins.to.is_tmp()) define(ins.to.index, &ins);
      for_each_operand(fn, ins, [&](Ref arg) { add_use(arg, UseKind::Ins, i); });
    }
    for_each_operand(block->terminator, [&](Ref arg) { add_use(arg, UseKind::Terminator, terminator_index); });
    for (const BlockCall &successor : block->terminator.successors)
      for (const Ref arg : successor.args) add_use(arg, UseKind::SuccessorArgument, terminator_index);
  }
  _uses = bts::VecGraph<Use>(fn.tmps.size(), edges);
}

u32 UseDefLists::def_count(TmpID tmp) const { return _defs.at(tmp.value).count; }

const Block *UseDefLists::def_block(TmpID tmp) const { return _defs.at(tmp.value).block; }

const Ins *UseDefLists::def_ins(TmpID tmp) const { return _defs.at(tmp.value).ins; }

std::span<const Use> UseDefLists::uses(TmpID tmp) const { return _uses.successors(tmp.value); }

} // namespace pepp::tc::tac
