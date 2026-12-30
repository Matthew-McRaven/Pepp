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

#include "core/compile/backend/riscv/spill.hpp"
#include <algorithm>
#include <iterator>
#include <ranges>
#include <span>
#include <utility>
#include "core/compile/backend/riscv/calling_convention.hpp"
#include "core/compile/backend/riscv/registers.hpp"
#include "core/compile/backend/stack_slot_coloring.hpp"
#include "core/compile/backend/unsupported.hpp"
#include "core/compile/ir_tac/analysis/cfg.hpp"
#include "core/compile/ir_tac/analysis/liveness.hpp"
#include "core/compile/ir_tac/analysis/loop_info.hpp"
#include "core/compile/ir_tac/traversal.hpp"
#include "core/compile/regalloc/instruction_cfg.hpp"
#include "core/compile/regalloc/instruction_liveness.hpp"

namespace pepp::tc::backend::riscv {

namespace {
using namespace tac;
using bts::DynamicBitset;

class Spiller {
public:
  explicit Spiller(Function &fn)
      : _fn(fn), _cfg(fn), _loops(fn, _cfg), _liveness(fn, _cfg), _costs(fn.tmps.size()), _spilled(fn.tmps.size()),
        _in(fn.blocks.size(), DynamicBitset(fn.tmps.size())), _placement{_in, std::vector<Ref>(fn.tmps.size())},
        _rewritten(fn.blocks.size()) {}

  SpillPlacement run() {
    require_enough_slots();
    for (const Block *block : _cfg.rpo) add_costs(*block);
    // Except for back edges, visit each block after its successors.
    for (const Block *block : _cfg.rpo | std::views::reverse) spill_block(*block);
    assign_slots();
    for (Block *block : _cfg.rpo) block->ins.assign(_rewritten[block->id].rbegin(), _rewritten[block->id].rend());
    return std::move(_placement);
  }

private:
  // Each value live at one point needs its own register or slot. Coloring takes gigabytes for thousands of values.
  void require_enough_slots() const {
    constexpr std::size_t slot_count = max_spill_bytes / word_bytes;
    for (const Block *block : _cfg.rpo)
      if (_liveness.max_pressure(block).integer > allocation_order.size() + slot_count) reject_pressure();
  }

  [[noreturn]] static void reject_pressure() { unsupported("a function with this many values live at once"); }

  // Adds the loop's weight for each definition and use. Passing a block argument also defines the parameter.
  void add_costs(const Block &block) {
    const auto weight = static_cast<double>(_loops.loop_weight(&block));
    const auto add = [&](Ref ref) {
      if (ref.is_tmp()) _costs[ref.index] += weight;
    };
    for (const Ins &ins : block.ins) add(ins.to);
    for_each_use(_fn, block, add);
    for (const auto &[successor, args] : block.terminator.successors)
      for (const TmpID param : successor->params) add(Ref::tmp(param));
  }

  // Must run before the new instructions replace the old ones, which the liveness reads.
  void assign_slots() {
    std::vector<TmpID> tmps;
    for (const std::size_t tmp : _spilled.set_bits()) tmps.push_back(TmpID{static_cast<u32>(tmp)});
    if (tmps.empty()) return;
    const regalloc::InstructionLiveness liveness(_fn, _liveness);
    const auto groups = color_slots(_fn, regalloc::build_instruction_cfg(_fn), liveness, _loops, tmps);
    if (groups.size() * word_bytes > max_spill_bytes) reject_pressure();
    for (const std::vector<TmpID> &group : groups) {
      const Ref slot = _fn.new_stack_slot({.size = word_bytes, .alignment = word_bytes});
      for (const TmpID tmp : group) _placement.stack_slots[tmp.value] = slot;
    }
    for (std::vector<Ins> &instructions : _rewritten)
      for (Ins &ins : instructions)
        if (ins.op.opcode == Opcode::Load && !ins.args[0]) ins.args[0] = _placement.stack_slots[ins.to.index];
        else if (ins.op.opcode == Opcode::Store && !ins.args[1])
          ins.args[1] = _placement.stack_slots[ins.args[0].index];
  }

  // Keeps at most the given number of temporaries, preferred before costliest, and spills the rest.
  void limit(DynamicBitset &live, std::size_t count, const DynamicBitset &preferred) {
    std::vector<std::size_t> tmps;
    std::ranges::copy(live.set_bits(), std::back_inserter(tmps));
    if (tmps.size() <= count) return;
    std::ranges::stable_sort(tmps, std::ranges::greater{},
                             [&](std::size_t tmp) { return std::pair(preferred.test(tmp), _costs[tmp]); });
    for (const std::size_t tmp : tmps | std::views::drop(count)) {
      live.reset(tmp);
      _spilled.set(tmp);
    }
  }
  void limit(DynamicBitset &live, std::size_t count) { limit(live, count, empty()); }

  DynamicBitset empty() const { return DynamicBitset(_costs.size()); }

  // Returns the header of the innermost loop closed by the block's back edge, or null.
  const Block *find_loop_header(const Block &block) const {
    const Block *ret = nullptr;
    for (const auto &[successor, args] : block.terminator.successors)
      if (_cfg.rpo_number(successor) <= _cfg.rpo_number(&block) &&
          (!ret || _cfg.rpo_number(successor) > _cfg.rpo_number(ret)))
        ret = successor;
    return ret;
  }

  // Returns the temporaries in registers at a back edge, preferring those read in the loop to those only live through
  // it.
  DynamicBitset find_loop_live_out(const Block &block, const Block &header) {
    DynamicBitset used = empty();
    std::size_t pressure = 0;
    for (const Block *member : _loops.blocks(&header)) {
      for_each_use(_fn, *member, [&](Ref ref) {
        if (ref.is_tmp()) used.set(ref.index);
      });
      pressure = std::max<std::size_t>(pressure, _liveness.max_pressure(member).integer);
    }
    DynamicBitset ret = _liveness.live_out(&block);
    ret &= used;
    limit(ret, allocation_order.size());
    if (ret.count() == allocation_order.size()) return ret;
    DynamicBitset through = _liveness.live_out(&block);
    through.reset(used);
    const std::size_t others = pressure - std::min(pressure, through.count());
    limit(through, allocation_order.size() - std::min(allocation_order.size(), std::max(others, ret.count())));
    ret |= through;
    return ret;
  }

  // Returns the edge's arguments and the temporaries in registers at the start of its target.
  DynamicBitset find_live_on_edge(const BlockCall &successor) const {
    DynamicBitset ret = _in[successor.block->id];
    for (const TmpID param : successor.block->params) ret.reset(param.value);
    for (const Ref arg : successor.args)
      if (arg.is_tmp()) ret.set(arg.index);
    return ret;
  }

  // Returns the temporaries in registers at the block's end. A loop exit keeps no spilled temporary in a register.
  DynamicBitset find_live_out(const Block &block) {
    if (const Block *header = find_loop_header(block)) return find_loop_live_out(block, *header);
    DynamicBitset ret = empty(), preferred = _liveness.live_out(&block);
    for (const BlockCall &successor : block.terminator.successors) {
      const DynamicBitset live = find_live_on_edge(successor);
      preferred &= live;
      const bool leaves_loop = _loops.loop_weight(&block) > _loops.loop_weight(successor.block);
      for (const std::size_t tmp : live.set_bits())
        if (!leaves_loop || !_spilled.test(tmp)) ret.set(tmp);
    }
    limit(ret, allocation_order.size(), preferred);
    return ret;
  }

  void spill_block(const Block &block) {
    _current = &_rewritten[block.id];
    DynamicBitset live = find_live_out(block);
    DynamicBitset operands = empty();
    _physical = {};
    for_each_operand(block.terminator, [&](Ref ref) { add_use(ref, live, operands); });
    limit(live, allocation_order.size() - _physical.size(), operands);
    for (const std::size_t tmp : _liveness.live_out(&block).set_bits())
      if (!live.test(tmp)) _spilled.set(tmp);
    _placement.live_out[block.id] = live;

    const std::vector<Ins> &old = block.ins;
    for (std::size_t end = old.size(); end > 0;) {
      std::size_t begin = end;
      while (begin > 0 && is_register_copy(old[begin - 1])) --begin;
      const bool after_call = begin > 0 && old[begin - 1].op.opcode == Opcode::Call;
      if (begin < end || after_call)
        spill_register_reads(live, std::span(old).subspan(begin, end - begin),
                             after_call ? caller_saved_registers : RegisterSet{});
      else spill_instruction(live, old[--begin]);
      end = begin;
      if (after_call) spill_instruction(live, old[--end]);
    }
    for (const TmpID param : block.params)
      if (live.test(param.value)) {
        live.reset(param.value);
        store(param.value);
      }
    _in[block.id] = live;
  }

  void add_use(Ref ref, DynamicBitset &live, DynamicBitset &operands) {
    if (ref.is_tmp()) {
      live.set(ref.index);
      operands.set(ref.index);
    } else if (is_allocatable(ref)) _physical.insert(ref.reg_id());
  }

  // Limits the live temporaries to the count, and reloads each dropped one below the current instruction.
  void limit_at_point(DynamicBitset &live, std::size_t count, const DynamicBitset &preferred) {
    DynamicBitset loaded = live;
    limit(live, count, preferred);
    loaded.reset(live);
    for (const std::size_t tmp : loaded.set_bits())
      _current->push_back({Opcode::Load, _fn.tmps[tmp].cls, Ref::tmp(TmpID{static_cast<u32>(tmp)}), {}});
  }

  // Stores a spilled temporary below its definition.
  void store(std::size_t tmp) {
    if (_spilled.test(tmp))
      _current->push_back({{Opcode::Store, word}, ValueClass::None, {}, {Ref::tmp(TmpID{static_cast<u32>(tmp)})}});
  }

  // Appends the instruction with its loads and store. Its result needs a register even if only the slot is read.
  void spill_instruction(DynamicBitset &live, const Ins &ins) {
    DynamicBitset operands = empty();
    if (ins.op.opcode == Opcode::Call) _physical = {};
    if (ins.to.is_tmp()) {
      live.set(ins.to.index);
      operands.set(ins.to.index);
    } else if (ins.to.kind == RefKind::Reg) _physical.erase(ins.to.reg_id());
    for_each_operand(_fn, ins, [&](Ref ref) { add_use(ref, live, operands); });
    limit_at_point(live, allocation_order.size() - _physical.size(), operands);
    if (ins.to.is_tmp()) {
      store(ins.to.index);
      live.reset(ins.to.index);
    }
    _current->push_back(ins);
  }

  // Treats consecutive copies from registers as one instruction, together with the registers overwritten by a call
  // above them.
  void spill_register_reads(DynamicBitset &live, std::span<const Ins> copies, RegisterSet overwritten) {
    DynamicBitset results = empty();
    for (const Ins &copy : copies)
      if (live.test(copy.to.index) || _spilled.test(copy.to.index)) results.set(copy.to.index);
    live |= results;
    limit_at_point(live, allocation_order.size() - _physical.size(), results);
    for (const std::size_t tmp : results.set_bits()) store(tmp);
    live.reset(results);
    for (const Ins &copy : copies) _physical.insert(copy.args[0].reg_id());
    overwritten |= _physical;
    limit_at_point(live, allocation_order.size() - overwritten.size(), empty());
    _current->insert(_current->end(), copies.rbegin(), copies.rend());
  }

  Function &_fn;
  ControlFlowGraph _cfg;
  LoopInfo _loops;
  Liveness _liveness;
  // Indexed by TmpID.
  std::vector<double> _costs;
  // Indexed by TmpID.
  DynamicBitset _spilled;
  // Indexed by Block::id. The non-parameter temporaries in registers at the start of each visited block.
  std::vector<DynamicBitset> _in;
  SpillPlacement _placement;
  // The argument and result registers written above the current point and read below.
  RegisterSet _physical;
  // Indexed by Block::id. The new instructions, last first. A load or store has a null address until assign_slots().
  std::vector<std::vector<Ins>> _rewritten;
  std::vector<Ins> *_current = nullptr;
};
} // namespace

SpillPlacement spill(Function &fn) { return Spiller(fn).run(); }

} // namespace pepp::tc::backend::riscv
