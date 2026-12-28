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

#include "core/compile/ir_ssa/transforms/promote.hpp"
#include <array>
#include <expected>
#include <fmt/format.h>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>
#include "core/compile/ir_ssa/analysis/cfg.hpp"
#include "core/compile/ir_ssa/analysis/liveness.hpp"
#include "core/compile/ir_ssa/analysis/use_def_lists.hpp"
#include "core/compile/ir_ssa/memory_access.hpp"
#include "core/compile/ir_ssa/names.hpp"
#include "core/compile/ir_ssa/pass_context.hpp"
#include "core/compile/ir_ssa/transforms/build_ssa.hpp"

namespace pepp::tc::ssa {

namespace {

enum class MissedReason : u8 { Redefined, Escapes, Volatile, MixedClasses, MixedSizes, ExtendsFloat };

// Indexed by MissedReason. Each reason completes "%<slot> stays in memory because ...".
constexpr std::array missed_remarks{
    MissedRemark{"SlotRedefined", "it has more than one definition"},
    MissedRemark{"SlotEscapes", "an instruction uses its address other than to load or store through it"},
    MissedRemark{"SlotVolatile", "it has a volatile access"},
    MissedRemark{"SlotMixedClasses", "its stores write values of different classes"},
    MissedRemark{"SlotMixedSizes", "its accesses differ in size"},
    MissedRemark{"SlotExtendsFloat", "a load extends its stored floating-point value"},
};
static_assert(missed_remarks.size() == std::to_underlying(MissedReason::ExtendsFloat) + 1,
              "promote: give every MissedReason a remark");

// A stack slot qualifying for promotion.
struct SlotInfo {
  Ref address;
  // The class of every stored value, or nullopt if the slot has no store.
  std::optional<ValueClass> cls;
  // The first load in layout order, or nullopt if there is none.
  std::optional<ProgramPoint> load;
};

// A slot qualifies if one alloc defines it, only non-volatile loads and stores use it as their address, they agree on
// size and stored class, and no load extends a stored float.
std::expected<SlotInfo, MissedReason> analyze_slot(const UseDefLists &lists, const DataLayout &layout, TmpID slot) {
  if (lists.def_count(slot) != 1) return std::unexpected(MissedReason::Redefined);
  const Ref address = Ref::tmp(slot);
  SlotInfo ret{.address = address};
  std::optional<u32> access_size;
  bool extended = false;
  for (const Use &use : lists.uses(slot)) {
    if (use.kind != UseKind::Ins) return std::unexpected(MissedReason::Escapes);
    const Ins &ins = *use.point.ins();
    if (is_volatile(ins.op)) return std::unexpected(MissedReason::Volatile);
    else if (ins.op.opcode == Opcode::Load) {
      if (!ret.load) ret.load = use.point;
      extended = extended || is_extending(ins);
    } else if (ins.op.opcode == Opcode::Store && ins.args[1] == address && ins.args[0] != address) {
      const auto cls = promoted_class(ins.op.type(), layout);
      if (ret.cls && ret.cls != cls) return std::unexpected(MissedReason::MixedClasses);
      ret.cls = cls;
    } else return std::unexpected(MissedReason::Escapes);
    const u32 bytes = load_store_size(ins);
    if (access_size && access_size != bytes) return std::unexpected(MissedReason::MixedSizes);
    access_size = bytes;
  }
  // An extending load becomes an Ext, which accepts only an integer operand.
  if (extended && ret.cls && !is_integer(*ret.cls)) return std::unexpected(MissedReason::ExtendsFloat);
  return ret;
}

void remark_missed(PassContext &context, const Function &fn, const Ins &alloc, std::string_view slot,
                 MissedReason reason) {
  const auto &remark = missed_remarks[std::to_underlying(reason)];
  context.remark(fn, observe::RemarkType::Missed, std::string(remark.name),
                 fmt::format("%{} stays in memory because {}", slot, remark.reason), alloc.location());
}
} // namespace

void promote(Function &fn, const Module &module, PassContext &context) {
  Block *entry = fn.entry();
  const UseDefLists lists(fn);
  std::vector<std::pair<Ins *, SlotInfo>> slots;
  NameState names(fn, module);
  for (Ins &ins : entry->ins) {
    if (ins.op.opcode != Opcode::Alloc) continue;
    const TmpID slot = ins.to.tmp_id();
    const auto info = analyze_slot(lists, module.layout, slot);
    if (!info) {
      if (context.keeps_remarks()) remark_missed(context, fn, ins, names.tmp(slot), info.error());
    } else {
      if (info->load && !info->cls && context.keeps_remarks())
        context.remark(fn, observe::RemarkType::Analysis, "SlotNeverStored",
                       fmt::format("%{} is read but never stored to", names.tmp(slot)), info->load->ins()->location());
      slots.emplace_back(&ins, *info);
    }
  }

  for (const auto &[alloc, info] : slots) {
    const Ref tmp = info.address;
    for (const Use &use : lists.uses(tmp.tmp_id())) {
      Ins &ins = ins_at(fn, use.point);
      if (ins.op.opcode == Opcode::Store) {
        ins.op = Opcode::Copy;
        ins.cls = *info.cls;
        ins.to = tmp;
        ins.args[1] = {};
      } else if (info.cls) ins.op = load_replacement(ins, *info.cls);
      else {
        ins.op = Opcode::Copy;
        ins.args = {undef, Ref{}};
      }
    }
    // The temporary held the slot's address and now holds the stored values, so give it their class.
    if (info.cls) fn.tmps[tmp.index].cls = *info.cls;
    // Liveness must not see the alloc as a definition.
    alloc->to = {};
  }
  // If a temporary is live into the entry block, some path loads the slot before storing to it.
  const Liveness liveness(fn, ControlFlowGraph(fn));
  for (const auto &[alloc, info] : slots)
    if (liveness.live_in(entry).test(info.address.index)) {
      if (context.keeps_remarks())
        context.remark(fn, observe::RemarkType::Analysis, "MaybeUninitialized",
                       fmt::format("%{} may be read before it is stored to", names.tmp(info.address.tmp_id())),
                       alloc->location());
      alloc->to = info.address;
      alloc->op = Opcode::Copy;
      alloc->cls = *info.cls;
      alloc->args = {undef, Ref{}};
    } else *alloc = nop;
  context.count(fn, PromoteCounter::SlotsPromoted, slots.size());
  if (!slots.empty()) context.count(fn, PromoteCounter::BlockParamsInserted, build_ssa(fn, module));
}

} // namespace pepp::tc::ssa
