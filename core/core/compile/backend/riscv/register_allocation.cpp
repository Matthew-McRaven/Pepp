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

#include "core/compile/backend/riscv/register_allocation.hpp"
#include <algorithm>
#include <array>
#include <ranges>
#include <span>
#include <stdexcept>
#include <utility>
#include <vector>
#include "core/compile/backend/riscv/registers.hpp"
#include "core/compile/backend/riscv/spill.hpp"
#include "core/compile/ir_tac/analysis/cfg.hpp"
#include "core/compile/ir_tac/analysis/loop_info.hpp"
#include "core/compile/ir_tac/transforms/parallel_copy.hpp"
#include "core/compile/ir_tac/transforms/place_blocks.hpp"
#include "core/compile/ir_tac/transforms/simplify_jumps.hpp"
#include "core/compile/ir_tac/traversal.hpp"
#include "core/ds/disjoint_set.hpp"

namespace pepp::tc::backend::riscv {

namespace {
using namespace tac;

// The temporaries held by registers at one point of the function.
class RegisterMap {
public:
  // Returns the temporary's register, or a null Ref for none.
  Ref find(TmpID tmp) const {
    const auto found = std::ranges::find(_tmps, tmp);
    return tmp && found != _tmps.end() ? Ref::reg(RegID{static_cast<u32>(found - _tmps.begin())}) : Ref{};
  }
  // Returns a null TmpID for a free or reserved register.
  TmpID occupant(RegID reg) const { return _tmps[reg.value]; }
  bool is_free(RegID reg) const { return !_used.contains(reg); }
  void assign(RegID reg, TmpID tmp) {
    _tmps[reg.value] = tmp;
    _used.insert(reg);
  }
  // Marks the register as holding a value other than a temporary (e.g., an argument of a call).
  void reserve(RegID reg) { assign(reg, {}); }
  void release(RegID reg) {
    _tmps[reg.value] = {};
    _used.erase(reg);
  }

private:
  // Indexed by RegID.
  std::array<TmpID, 32> _tmps{};
  RegisterSet _used;
};

// Joins each block parameter with its arguments, so that they can share a register.
bts::DisjointSet join_block_params(const Function &fn) {
  bts::DisjointSet ret(fn.tmps.size());
  for (const Block *block : fn.blocks)
    for (const auto &[successor, args] : block->terminator.successors)
      for (std::size_t i = 0; i < args.size(); ++i)
        if (args[i].is_tmp()) ret.unite(args[i].index, successor->params[i].value);
  return ret;
}

class RegisterAllocator {
public:
  RegisterAllocator(Function &fn, SpillPlacement placement)
      : _fn(fn), _cfg(fn), _placement(std::move(placement)), _groups(join_block_params(fn)), _hints(fn.tmps.size()),
        _avoided(fn.tmps.size()), _last(fn.tmps.size()), _on_entry(fn.blocks.size()), _on_exit(fn.blocks.size()) {}

  void run() {
    for (const Block *block : _fn.blocks) find_avoided_registers(*block);
    for (const Ins &ins : _fn.entry()->ins)
      if (is_register_copy(ins)) add_hint(ins.to.tmp_id(), ins.args[0].reg_id());
    std::vector<Block *> blocks = _fn.blocks;
    LoopInfo(_fn, _cfg).sort_by_weight(blocks);
    for (Block *block : blocks | std::views::reverse) allocate_block(*block);
    pass_block_arguments();
  }

private:
  // Adds to each group the registers occupied by other values while one of its temporaries is live (e.g., by a call).
  void find_avoided_registers(const Block &block) {
    bts::DynamicBitset live = _placement.live_out[block.id];
    // The argument and result registers set by copies above the current point and read below.
    RegisterSet physical;
    const auto add_use = [&](Ref ref) {
      if (ref.is_tmp()) live.set(ref.index);
      else if (is_allocatable(ref)) physical.insert(ref.reg_id());
    };
    const auto avoid = [&](RegisterSet registers) {
      if (registers.empty()) return;
      for (const std::size_t tmp : live.set_bits()) _avoided[_groups.find(static_cast<u32>(tmp))] |= registers;
    };
    for_each_operand(block.terminator, add_use);
    avoid(physical);
    for (const Ins &ins : block.ins | std::views::reverse) {
      if (ins.to.is_tmp()) live.reset(ins.to.index);
      else if (ins.to.kind == RefKind::Reg) physical.erase(ins.to.reg_id());
      if (ins.op.opcode == Opcode::Call) {
        avoid(caller_saved_registers);
        physical = {};
      }
      // Reading a parameter or result register does not keep it from a temporary live across the read.
      if (!is_register_copy(ins)) for_each_operand(_fn, ins, add_use);
      avoid(physical);
    }
  }

  // Keeps the first hint, which comes from the most frequent block.
  void add_hint(TmpID tmp, RegID reg) {
    Ref &hint = _hints[_groups.find(tmp.value)];
    if (!hint) hint = Ref::reg(reg);
  }

  bool try_assign(RegisterMap &map, TmpID tmp, RegID reg) {
    if (!map.is_free(reg)) return false;
    map.assign(reg, tmp);
    _last[tmp.value] = Ref::reg(reg);
    add_hint(tmp, reg);
    return true;
  }
  bool try_last(RegisterMap &map, TmpID tmp) {
    const Ref last = _last[tmp.value];
    return last && try_assign(map, tmp, last.reg_id());
  }
  bool try_hint(RegisterMap &map, TmpID tmp) {
    const u32 group = _groups.find(tmp.value);
    const Ref hint = _hints[group];
    return hint && !_avoided[group].contains(hint.reg_id()) && try_assign(map, tmp, hint.reg_id());
  }

  // Returns the temporary's register, after choosing one if it has none.
  Ref allocate(RegisterMap &map, TmpID tmp) {
    if (const Ref reg = map.find(tmp)) return reg;
    const RegisterSet avoided = _avoided[_groups.find(tmp.value)];
    if (!try_last(map, tmp) && !try_hint(map, tmp) &&
        std::ranges::none_of(allocation_order,
                             [&](RegID reg) { return !avoided.contains(reg) && try_assign(map, tmp, reg); }) &&
        std::ranges::none_of(allocation_order, [&](RegID reg) { return try_assign(map, tmp, reg); }))
      throw std::logic_error("allocate_registers: spill() left too many temporaries in registers");
    return map.find(tmp);
  }

  Ref allocated(RegisterMap &map, Ref ref) { return ref.is_tmp() ? allocate(map, ref.tmp_id()) : ref; }
  // Adds a memory operand for a changed base, since other instructions may share the old one.
  Ref allocated_operand(RegisterMap &map, Ref ref) {
    if (ref.kind != RefKind::Mem || !base_of(_fn, ref).is_tmp()) return allocated(map, ref);
    const MemoryOperand old = _fn.mems[ref.index];
    return _fn.new_memory_operand(allocated(map, old.base), old.offset);
  }

  // Returns registers for the temporaries live out of the block, preferring last and hinted registers.
  RegisterMap allocate_live_out(const Block &block) {
    RegisterMap ret;
    const bts::DynamicBitset &live = _placement.live_out[block.id];
    for (const std::size_t tmp : live.set_bits()) try_last(ret, TmpID{static_cast<u32>(tmp)});
    for (const std::size_t i : live.set_bits())
      if (const TmpID tmp{static_cast<u32>(i)}; !ret.find(tmp)) try_hint(ret, tmp);
    for (const std::size_t tmp : live.set_bits()) allocate(ret, TmpID{static_cast<u32>(tmp)});
    return ret;
  }

  void allocate_block(Block &block) {
    RegisterMap map = allocate_live_out(block);
    _on_exit[block.id] = map;
    block.terminator.arg = allocated(map, block.terminator.arg);
    block.terminator.rhs = allocated(map, block.terminator.rhs);
    if (block.terminator.op == TerminatorOp::Ret)
      for_each_operand(block.terminator, [&](Ref ref) { map.reserve(ref.reg_id()); });

    const std::vector<Ins> old = std::exchange(block.ins, {});
    // In reverse order.
    std::vector<Ins> rewritten;
    for (std::size_t end = old.size(); end > 0;) {
      std::size_t begin = end;
      while (begin > 0 && is_register_copy(old[begin - 1])) --begin;
      const bool after_call = begin > 0 && old[begin - 1].op.opcode == Opcode::Call;
      if (begin < end || after_call) {
        const auto copies = std::span(old).subspan(begin, end - begin);
        const auto moves = allocate_register_reads(map, copies, after_call ? caller_saved_registers : RegisterSet{});
        rewritten.insert(rewritten.end(), moves.rbegin(), moves.rend());
        if (after_call) allocate_call(map, rewritten.emplace_back(old[--begin]));
      } else if (Ins ins = old[--begin]; allocate_instruction(map, ins)) rewritten.push_back(ins);
      end = begin;
    }
    block.ins.assign(rewritten.rbegin(), rewritten.rend());
    _on_entry[block.id] = map;
  }

  // Replaces the instruction's temporaries by registers. Returns false for a copy of a register to itself.
  bool allocate_instruction(RegisterMap &map, Ins &ins) {
    if (ins.op.opcode == Opcode::Copy && ins.to.kind == RefKind::Reg && ins.args[0].is_tmp())
      add_hint(ins.args[0].tmp_id(), ins.to.reg_id());
    if (ins.to.is_tmp()) {
      const Ref reg = map.find(ins.to.tmp_id());
      ins.to = reg ? reg : zero;
    }
    if (ins.to.kind == RefKind::Reg) map.release(ins.to.reg_id());
    for (Ref &arg : ins.args) arg = allocated_operand(map, arg);
    return ins.op.opcode != Opcode::Copy || ins.to != ins.args[0];
  }

  // Returns moves from the registers read by a run of copies, and from new registers of any temporaries displaced by
  // the copied or overwritten registers.
  std::vector<Ins> allocate_register_reads(RegisterMap &map, std::span<const Ins> copies, RegisterSet overwritten) {
    const RegisterMap below = map;
    std::vector<Ins> moves;
    for (const Ins &copy : copies) {
      overwritten.insert(copy.args[0].reg_id());
      if (const Ref reg = map.find(copy.to.tmp_id())) {
        map.release(reg.reg_id());
        if (reg != copy.args[0]) moves.push_back({Opcode::Copy, copy.cls, reg, {copy.args[0]}});
      }
    }
    std::vector<TmpID> displaced;
    for (const RegID reg : allocation_order)
      if (overwritten.contains(reg)) {
        if (const TmpID tmp = map.occupant(reg)) displaced.push_back(tmp);
        map.reserve(reg);
      }
    for (const TmpID tmp : displaced) {
      const Ref source = allocate(map, tmp);
      moves.push_back({Opcode::Copy, _fn.tmps[tmp.value].cls, below.find(tmp), {source}});
    }
    return sequence_moves(std::move(moves));
  }

  // Frees the caller-saved registers, except those of the call's arguments.
  void allocate_call(RegisterMap &map, Ins &call) {
    for (const RegID reg : allocation_order)
      if (caller_saved_registers.contains(reg)) map.release(reg);
    for (const Ref arg : call_site(_fn, call).args) map.reserve(arg.reg_id());
    call.args[0] = allocated_operand(map, call.args[0]);
  }

  static std::vector<Ins> sequence_moves(std::vector<Ins> moves) {
    return sequence_copies(std::move(moves), [](ValueClass) { return scratch; });
  }

  // Moves values between registers and stack slots on each edge, and removes the block parameters.
  void pass_block_arguments() {
    replace_block_params(_fn, [&](const Block &pred, const BlockCall &successor) {
      std::vector<Ins> ret;
      for (const Ins &move : sequence_moves(find_edge_moves(pred, successor))) append_move(ret, move);
      return ret;
    });
  }

  // The result or operand of a move may be the slot of a spilled temporary.
  std::vector<Ins> find_edge_moves(const Block &pred, const BlockCall &successor) const {
    std::vector<Ins> ret;
    const RegisterMap &after = _on_entry[successor.block->id];
    const auto add = [&](Ref to, Ref source) {
      if (source.is_tmp()) source = location(_on_exit[pred.id], source.tmp_id());
      if (!source) throw std::logic_error("allocate_registers: no location holds a value passed along an edge");
      if (source != to && source != undef) ret.push_back({Opcode::Copy, ValueClass::I32, to, {source}});
    };
    const auto &params = successor.block->params;
    for (const RegID reg : allocation_order)
      if (const TmpID tmp = after.occupant(reg); tmp && !std::ranges::contains(params, tmp))
        add(Ref::reg(reg), Ref::tmp(tmp));
    for (std::size_t i = 0; i < params.size(); ++i)
      if (const Ref to = location(after, params[i])) add(to, successor.args[i]);
    return ret;
  }

  // Returns the temporary's register or else its slot, or a null Ref for an unused temporary.
  Ref location(const RegisterMap &map, TmpID tmp) const {
    const Ref reg = map.find(tmp);
    return reg ? reg : _placement.stack_slots[tmp.value];
  }

  // Appends a move, using a load or store for a stack slot.
  static void append_move(std::vector<Ins> &out, const Ins &move) {
    const Ref source = move.args[0];
    const bool stores = move.to.kind == RefKind::Slot;
    const Ref reg = !stores ? move.to : source.kind == RefKind::Reg ? source : memory_scratch;
    if (reg != source)
      out.push_back({source.kind == RefKind::Slot ? Opcode::Load : Opcode::Copy, move.cls, reg, {source}});
    if (stores) out.push_back({{Opcode::Store, word}, ValueClass::None, {}, {reg, move.to}});
  }

  Function &_fn;
  ControlFlowGraph _cfg;
  SpillPlacement _placement;
  bts::DisjointSet _groups;
  // Indexed by the representative of a group. The register to try first.
  std::vector<Ref> _hints;
  // Indexed by the representative of a group.
  std::vector<RegisterSet> _avoided;
  // Indexed by TmpID. The register assigned most recently.
  std::vector<Ref> _last;
  // Indexed by Block::id.
  std::vector<RegisterMap> _on_entry, _on_exit;
};
} // namespace

void allocate_registers(Function &fn) {
  RegisterAllocator(fn, spill(fn)).run();
  fn.tmps.resize(1);
  simplify_jumps(fn);
  place_blocks(fn);
}

} // namespace pepp::tc::backend::riscv
