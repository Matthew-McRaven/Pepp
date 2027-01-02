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

#include <map>
#include <optional>
#include <variant>
#include <vector>
#include "core/compile/ir_tac/block.hpp"
#include "core/compile/ir_tac/call_site.hpp"
#include "core/compile/ir_tac/constant.hpp"
#include "core/compile/ir_tac/linkage.hpp"
#include "core/compile/ir_tac/ref.hpp"
#include "core/compile/ir_tac/signature.hpp"
#include "core/compile/ir_tac/stack_frame.hpp"
#include "core/compile/ir_tac/tmp.hpp"
#include "core/compile/source/debug_location.hpp"
#include "core/compile/source/source_table.hpp"
#include "core/ds/alloc/object_arena.hpp"
#include "core/ds/hashed_string_pool.hpp"

namespace pepp::tc::tac {

// Allocate from the arena each Block and the arrays spanned by signatures and call sites. Intern strings in the Module.
struct Function {
  bts::ObjectArena arena;
  bts::StringID name;
  Linkage linkage = Linkage::External;
  Section section;
  bool is_noinline = false;
  // The entry block's parameters (in the same order) and each Ret's value have these types.
  Signature signature;
  // In layout order, the entry block first.
  std::vector<Block *> blocks;
  // Indexed by TmpID. Index 0 is unused.
  std::vector<Tmp> tmps{Tmp{}};
  // Indexed by ConID. Entries 0 and 1 are undef and zero_con.
  std::vector<Con> cons{Con{}, Con{i64{0}}};
  // Indexed by CallID. Index 0 is unused.
  std::vector<CallSite> calls{CallSite{}};
  // Indexed by SlotID. Index 0 is unused.
  std::vector<StackSlot> stack_slots{StackSlot{}};
  // Indexed by MemID. Index 0 is unused.
  std::vector<MemoryOperand> mems{MemoryOperand{}};
  // Indexed by SourceLocationID. Entry 0 means no location.
  std::vector<support::DebugLocation> locations{support::DebugLocation{}};
  // The first location recorded, if any. In C, it is that of the function's name.
  static constexpr SourceLocationID prologue_location{1};
  // The inverse of locations. Only get_location() may add to either.
  std::map<support::DebugLocation, SourceLocationID> location_ids{{support::DebugLocation{}, SourceLocationID{}}};

  // Callers must place the block (e.g., with Builder::switch_to_block()).
  Block *new_block(bts::StringID name);
  Ref new_tmp(ValueClass cls, bts::StringID name = {});
  // Returns a Ref to the constant, appending to cons only if no entry equals it.
  Ref get_con(const Con &con);
  // Copies the arguments and parameter types into the arena. The returned Ref is a Call's second operand.
  Ref new_call_site(const CallSite &site);
  Ref new_stack_slot(const StackSlot &slot);
  // Returns the base itself for offset 0. The base must not be a symbol address, which holds its own offset.
  Ref new_memory_operand(Ref base, i64 offset);
  // Returns the ID of the location, appending to locations only if no entry equals it.
  SourceLocationID get_location(const support::DebugLocation &location);

  Block *entry() const noexcept { return blocks.empty() ? nullptr : blocks.front(); }
  // Returns true for a register or a table index in range. Entry 0 is out of range, except in cons.
  bool is_valid(Ref ref) const noexcept {
    switch (ref.kind) {
    case RefKind::Tmp: return ref.index != 0 && ref.index < tmps.size();
    case RefKind::Con: return ref.index < cons.size();
    case RefKind::Call: return ref.index != 0 && ref.index < calls.size();
    case RefKind::Reg: return true;
    case RefKind::Slot: return ref.index != 0 && ref.index < stack_slots.size();
    case RefKind::Mem: return ref.index != 0 && ref.index < mems.size();
    }
    return false;
  }
  // Returns true for a Block placed in this function, and false for null.
  bool is_valid(const Block *block) const noexcept {
    return block && block->id < blocks.size() && blocks[block->id] == block;
  }
  // Returns null unless the ID indexes a location in a file of the table. Changing locations invalidates the pointer.
  const support::DebugLocation *find_location(SourceLocationID id, const support::SourceFileTable &sources) const {
    const bool known = id.value < locations.size() && sources.contains(locations[id.value].source.file);
    return known ? &locations[id.value] : nullptr;
  }
};

inline void renumber_blocks(Function &fn) {
  for (u32 id = 0; id < fn.blocks.size(); ++id) fn.blocks[id]->id = id;
}

// Returns the class of a temporary, or I64, which keeps all 64 bits of a constant, for an operand without a class.
inline ValueClass class_of(const Function &fn, Ref ref) {
  return ref.is_tmp() ? fn.tmps[ref.index].cls : ValueClass::I64;
}

// Returns the value of an integer constant, or nullopt for any other operand.
inline std::optional<i64> integer_constant(const Function &fn, Ref ref) {
  if (ref.kind != RefKind::Con) return std::nullopt;
  const auto *value = std::get_if<i64>(&fn.cons[ref.index].value);
  return value ? std::optional{*value} : std::nullopt;
}

// Returns null unless the operand is a symbol address. Changing Function::cons invalidates the pointer.
inline const SymbolAddress *symbol_address(const Function &fn, Ref ref) {
  return ref.kind == RefKind::Con ? std::get_if<SymbolAddress>(&fn.cons[ref.index].value) : nullptr;
}

// Returns the base of a memory operand, and any other operand unchanged.
inline Ref base_of(const Function &fn, Ref ref) { return ref.kind == RefKind::Mem ? fn.mems[ref.index].base : ref; }

// Callers must pass a call. Changing Function::calls invalidates the reference.
inline const CallSite &call_site(const Function &fn, const Ins &ins) { return fn.calls[ins.args[1].index]; }

// Callers must not pass a terminator's point. Adding or erasing an instruction in the block invalidates the reference.
inline Ins &ins_at(Function &fn, const ProgramPoint &point) { return fn.blocks[point.block->id]->ins[point.index]; }

} // namespace pepp::tc::tac
