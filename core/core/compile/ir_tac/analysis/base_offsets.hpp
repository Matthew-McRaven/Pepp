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

#include <optional>
#include <variant>
#include <vector>
#include "core/compile/ir_tac/analysis/cfg.hpp"
#include "core/compile/ir_tac/analysis/use_def_lists.hpp"
#include "core/compile/ir_tac/function.hpp"
#include "core/ds/hashed_string_pool.hpp"
#include "core/integers.h"

namespace pepp::tc::tac {

// An integer, or an address as a base plus a byte offset.
struct BaseOffset {
  // A byval parameter, the result of an Alloc or of a call returning an aggregate, a symbol, or nothing for an integer.
  // resolve() may also return any other temporary as an unknown base (e.g., a loaded pointer).
  std::variant<std::monostate, TmpID, bts::StringID> base;
  // The integer itself if there is no base. Sign-extended from the temporary's class.
  i64 offset = 0;
  // Returns true for an address, and false for an integer.
  bool has_base() const noexcept { return !std::holds_alternative<std::monostate>(base); }
  bool operator==(const BaseOffset &) const = default;
};

// Returns the base and offset of a constant, or nullopt if it is neither an integer nor a symbol's address.
std::optional<BaseOffset> constant_base_offset(const Function &fn, Ref ref);

// Returns the base of an address if it is a temporary, or the null TmpID otherwise.
inline TmpID base_tmp(const BaseOffset &address) {
  const auto *base = std::get_if<TmpID>(&address.base);
  return base ? *base : TmpID{};
}

// Returns the base of an address if it is a symbol, or the null ID otherwise.
inline bts::StringID base_symbol(const BaseOffset &address) {
  const auto *base = std::get_if<bts::StringID>(&address.base);
  return base ? *base : bts::StringID{};
}

// The bases and offsets of a function's operands, like QBE's Alias and LLVM's GetPointerBaseWithConstantOffset. Known
// bases are Allocs, aggregate call results, byval arguments and symbols. A byval argument must be on the stack. A
// temporary without an integer class, or with several definitions, is its own unknown base at offset 0. Any change to
// the function invalidates the offsets.
class BaseOffsets {
public:
  // The function must outlive the offsets.
  BaseOffsets(const Function &fn, const ControlFlowGraph &cfg, const UseDefLists &lists);

  // Returns null if the temporary has no known base and offset.
  const BaseOffset *find(TmpID tmp) const;
  // Like find(TmpID), but also accepts an integer or symbol constant.
  std::optional<BaseOffset> find(Ref ref) const;
  // Unlike find(), also returns unknown bases. Such a base holds a single value only in SSA form. Returns nullopt for a
  // null Ref, a call site, undef or a floating-point constant. A constant keeps its offset as written.
  std::optional<BaseOffset> resolve(Ref ref) const;

private:
  const Function &_fn;
  // The base and offset of each temporary with a known base, indexed by TmpID.
  std::vector<std::optional<BaseOffset>> _offsets;
  // Indexed by TmpID.
  std::vector<std::optional<BaseOffset>> _offsets_from_unknown;
};

// The sum of a known address or integer and a variable offset.
struct IndexedAddress {
  BaseOffset known_address;
  // In bytes.
  TmpID index;
  bool operator==(const IndexedAddress &) const = default;
};

// Splits the result of adding a variable to a known address or integer. Returns nullopt for any other instruction.
std::optional<IndexedAddress> indexed_address(const Ins &ins, const BaseOffsets &base_offsets);

} // namespace pepp::tc::tac
