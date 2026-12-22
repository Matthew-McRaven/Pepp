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
#include <utility>
#include "core/compile/ir_ssa/analysis/cfg.hpp"
#include "core/compile/ir_ssa/analysis/liveness.hpp"
#include "core/compile/ir_ssa/analysis/use_def_lists.hpp"
#include "core/compile/ir_ssa/names.hpp"
#include "core/compile/ir_ssa/pass_context.hpp"

namespace pepp::tc::ssa {

namespace {

// Indexed by PromoteCounter minus first_pass_counter.
constexpr std::array<std::string_view, 1> counter_names{"slots_promoted"};
static_assert(counter_names.size() == std::to_underlying(PromoteCounter::Count) - first_pass_counter,
              "promote: name every PromoteCounter");

// The reason a stack slot stays in memory.
enum class MissedReason : u8 { Redefined, Escapes, Volatile, MixedClasses, MixedSizes, ExtendsFloat };

struct MissedRemark {
  std::string_view name;
  // Completes "%<slot> stays in memory because ...".
  std::string_view reason;
};

// Indexed by MissedReason.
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

// The address, stored class and first load of a stack slot that qualifies for promotion.
struct SlotInfo {
  // The result of the slot's alloc.
  Ref address;
  // The class of every stored value, or nullopt if the slot has no store.
  std::optional<ValueClass> cls;
  // The first load in layout order, or nullopt if there is none.
  std::optional<InsSite> load;
};

// Returns the number of bytes accessed by a Load or Store.
u32 load_store_size(const Ins &ins) {
  // A load without a data type reads as many bytes as its result class holds.
  const u32 width = ins.op.type().bits;
  return width ? width / 8 : size_of(ins.cls);
}

// Returns true if the Load has a data type, since a typed Load always widens.
bool is_extending(const Ins &load) { return load.op.type().bits != 0; }

// Returns the stored class and first load of a slot, or the reason it must stay in memory.
std::expected<SlotInfo, MissedReason> analyze_slot(const UseDefLists &lists, const c::DataLayout &layout, TmpID slot) {
  if (lists.def_count(slot) != 1) return std::unexpected(MissedReason::Redefined);
  const Ref address = Ref::tmp(slot);
  SlotInfo ret{.address = address};
  std::optional<u32> access_size;
  bool extended = false;
  for (const Use &use : lists.uses(slot)) {
    if (use.kind != UseKind::Ins) return std::unexpected(MissedReason::Escapes);
    const Ins &ins = use.site.block->ins[use.site.index];
    if (is_volatile(ins.op)) return std::unexpected(MissedReason::Volatile);
    else if (ins.op.op == Op::Load) {
      if (!ret.load) ret.load = use.site;
      extended = extended || is_extending(ins);
    } else if (ins.op.op == Op::Store && ins.args[1] == address && ins.args[0] != address) {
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

std::string_view promote_counter_name(u32 index) noexcept {
  return pass_counter_name(counter_names, index);
}

std::vector<VerifierError> promote(Function &fn, const Module &module, PassContext *context) {
  Block *start = fn.start();
  const UseDefLists lists(fn);
  std::vector<std::pair<Ins *, SlotInfo>> slots;
  std::vector<VerifierError> errors;
  NameState names(fn, module);
  for (Ins &ins : start->ins) {
    if (ins.op.op != Op::Alloc) continue;
    const TmpID slot = ins.to.tmp_id();
    const auto info = analyze_slot(lists, module.layout, slot);
    if (!info) {
      if (context && context->keeps_remarks()) remark_missed(*context, fn, ins, names.tmp(slot), info.error());
    } else if (info->load && !info->cls)
      errors.push_back({.code = VerifierErrorCode::Slot_NeverStored,
                        .subject = *info->load,
                        .argument = std::string(names.tmp(slot))});
    else slots.emplace_back(&ins, *info);
  }
  if (!errors.empty()) return errors;

  for (const auto &[alloc, info] : slots) {
    const Ref tmp = info.address;
    for (const Use &use : lists.uses(tmp.tmp_id())) {
      // InsSite::block is const, so reach the mutable block through the function.
      Ins &ins = fn.blocks[use.site.block->id]->ins[use.site.index];
      if (ins.op.op == Op::Store) {
        ins.op = Op::Copy;
        ins.cls = *info.cls;
        ins.to = tmp;
        ins.args[1] = {};
      } else if (is_extending(ins)) ins.op = {Op::Ext, ins.op.type()};
      else ins.op = is_integer(ins.cls) == is_integer(*info.cls) ? Op::Copy : Op::Bitcast;
    }
    // The temporary held the slot's address and now holds the stored values, so give it their class.
    if (info.cls) fn.tmps[tmp.index].cls = *info.cls;
    // Clear the result, since the alloc no longer defines the temporary.
    alloc->to = {};
  }
  // If a temporary is live into the start block, some path loads the slot before storing to it. Define the temporary as
  // undef on that path.
  const Liveness liveness(fn, ControlFlowGraph(fn));
  for (const auto &[alloc, info] : slots)
    if (liveness.live_in(start).test(info.address.index)) {
      alloc->to = info.address;
      alloc->op = Op::Copy;
      alloc->cls = *info.cls;
      alloc->args = {undef, Ref{}};
    } else *alloc = {Op::Nop, ValueClass::I16};
  if (context) context->count(fn, std::to_underlying(PromoteCounter::SlotsPromoted), slots.size());
  return {};
}

} // namespace pepp::tc::ssa
