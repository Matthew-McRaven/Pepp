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

#include "core/compile/ir_tac/analysis/alias_analysis.hpp"
#include "core/compile/ir_tac/analysis/global_alias.hpp"
#include "core/compile/ir_tac/memory_access.hpp"
#include "core/compile/ir_tac/traversal.hpp"
#include "core/compile/ir_tac/value_class.hpp"
#include "core/ds/dynamic_bitset.hpp"
#include "core/math/bitmanip/mask.hpp"

namespace pepp::tc::tac {
namespace {

// Callers must skip a non-call instruction whose result has a known base.
template <typename F> void for_each_escaping_operand(const Function &fn, const Ins &ins, F &&f) {
  switch (ins.op.opcode) {
  // A load or blit only reads or writes the memory at an address.
  case Opcode::Load: [[fallthrough]];
  case Opcode::Blit: break;
  // A store writes its first operand to memory, so only that operand escapes.
  case Opcode::Store: f(ins.args[0]); break;
  case Opcode::Call: {
    const CallSite &site = call_site(fn, ins);
    f(ins.args[0]);
    // A StructArgument passes the callee a copy, so the operand does not escape.
    for (std::size_t i = 0; i < site.args.size(); ++i)
      if (!site.signature.params[i].is_byval()) f(site.args[i]);
    break;
  }
  // vaarg and vastart access the argument list without a load or store, so the list's address escapes.
  default: for_each_operand(fn, ins, f);
  }
}

template <typename F> void for_each_escaping_operand(const Function &fn, const Terminator &terminator, F &&f) {
  // Returning an aggregate copies the bytes, so the operand of that Ret does not escape.
  if (terminator.op != TerminatorOp::Ret || !fn.signature.result.aggregate) f(terminator.arg);
  for (const BlockCall &successor : terminator.successors)
    for (const Ref arg : successor.args) f(arg);
}

// Compares two locations with a common base, wrapping their distance at the pointer's width.
AliasResult compare_offsets(const MemoryLocation &first, const MemoryLocation &second, u8 pointer_bytes) {
  const u64 difference = static_cast<u64>(first.address.offset) - static_cast<u64>(second.address.offset);
  const u64 second_to_first = difference & bits::mask(pointer_bytes);
  const u64 first_to_second = (0 - difference) & bits::mask(pointer_bytes);
  if (second_to_first < second.size) return {Aliasing::MustAlias, static_cast<i64>(second_to_first)};
  else if (first_to_second < first.size) return {Aliasing::MustAlias, static_cast<i64>(0 - first_to_second)};
  return {Aliasing::NoAlias};
}

// Returns the bases of volatile accesses, as a bit set indexed by TmpID.
bts::DynamicBitset find_volatile_bases(const Function &fn, const BaseOffsets &offsets) {
  bts::DynamicBitset ret(fn.tmps.size());
  for (const Block *block : fn.blocks)
    for (const Ins &ins : block->ins)
      if (is_volatile(ins.op))
        for (const auto &access : {read_access(ins), write_access(ins)})
          if (access)
            if (const auto address = offsets.resolve(access->address)) ret.set(base_tmp(*address).value);
  return ret;
}

} // namespace

void for_each_escaping_address(const Function &fn, const BaseOffsets &offsets,
                               const std::function<void(const BaseOffset &)> &f) {
  const auto escape = [&](Ref ref) {
    if (const auto address = offsets.resolve(ref)) f(*address);
  };
  // BaseOffsets already resolved every temporary, so any block order works.
  for (const Block *block : fn.blocks) {
    for (const Ins &ins : block->ins)
      // A call computes no base from its operands. Elsewhere, the uses of a result with a known base decide what
      // escapes.
      if (ins.op.opcode == Opcode::Call || !ins.to || !offsets.find(ins.to.tmp_id()))
        for_each_escaping_operand(fn, ins, escape);
    for_each_escaping_operand(fn, block->terminator, escape);
  }
}

AliasAnalysis::AliasAnalysis(const Function &fn, const BaseOffsets &offsets, const DataLayout &layout,
                             const GlobalAliasAnalysis *globals)
    : _locals(fn.tmps.size(), LocalState::NotLocal), _globals(globals),
      _pointer_bytes(size_of(pointer_class(layout).value())) {
  // A local is the base of its own address.
  for (u32 index = 1; index < fn.tmps.size(); ++index)
    if (const BaseOffset *entry = offsets.find(TmpID{index}); entry && *entry == BaseOffset{TmpID{index}, 0})
      _locals[index] = LocalState::Unescaped;

  for_each_escaping_address(fn, offsets, [&](const BaseOffset &address) {
    if (state_of(address) != LocalState::NotLocal) _locals[base_tmp(address).value] = LocalState::Escaped;
  });
}

bool AliasAnalysis::escapes(const BaseOffset &address) const { return state_of(address) != LocalState::Unescaped; }

AliasResult AliasAnalysis::alias(const MemoryLocation &first, const MemoryLocation &second) const {
  if (first.address.base == second.address.base) return compare_offsets(first, second, _pointer_bytes);
  else if (never_aliases(first.address, second.address) || never_aliases(second.address, first.address))
    return {Aliasing::NoAlias};
  // Any remaining bases may be equal if neither is a local (e.g., an external symbol and a constant address).
  else if (state_of(first.address) == LocalState::NotLocal && state_of(second.address) == LocalState::NotLocal)
    return {Aliasing::MayAlias};
  // An escaped local may share an address only with an unknown base or a constant. C23 6.3.2.3p5 leaves the conversion
  // of an integer to a pointer to the implementation, and cc lets the result point to such a local.
  else if ((is_unknown(first.address) && escapes(second.address)) ||
           (is_unknown(second.address) && escapes(first.address)))
    return {Aliasing::MayAlias};
  return {Aliasing::NoAlias};
}

AliasAnalysis::LocalState AliasAnalysis::state_of(const BaseOffset &address) const {
  const TmpID base = base_tmp(address);
  return base ? _locals.at(base.value) : LocalState::NotLocal;
}

bool AliasAnalysis::is_unknown(const BaseOffset &address) const {
  return !base_symbol(address) && state_of(address) == LocalState::NotLocal;
}

bool AliasAnalysis::never_aliases(const BaseOffset &address, const BaseOffset &other) const {
  const bts::StringID symbol = base_symbol(address);
  if (!_globals || !symbol) return false;
  // Internal data never overlaps another symbol, even if its address escapes.
  else if (base_symbol(other)) return _globals->is_internal_data(symbol);
  return !_globals->address_escapes(symbol);
}

std::vector<const Ins *> find_unescaped_allocs(const Function &fn, const BaseOffsets &offsets,
                                               const AliasAnalysis &aliases) {
  const bts::DynamicBitset volatile_bases = find_volatile_bases(fn, offsets);
  std::vector<const Ins *> ret;
  for (const Ins &ins : fn.entry()->ins)
    if (ins.op.opcode == Opcode::Alloc && integer_constant(fn, ins.args[0]) && !aliases.escapes({ins.to.tmp_id(), 0}) &&
        !volatile_bases.test(ins.to.index))
      ret.push_back(&ins);
  return ret;
}

} // namespace pepp::tc::tac
