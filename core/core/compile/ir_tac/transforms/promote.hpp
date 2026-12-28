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

#include <array>
#include <utility>
#include "core/compile/ir_tac/function.hpp"
#include "core/compile/ir_tac/module.hpp"
#include "core/compile/ir_tac/tac_counters.hpp"
#include "core/compile/remarks/pass_log.hpp"

namespace pepp::tc::tac {

class PassContext;

enum class PromoteCounter : u32 {
  SlotsPromoted = first_pass_counter,
  BlockParamsInserted,
  Count,
};

inline constexpr auto promote_counter_names =
    pass_counter_names<PromoteCounter>("slots_promoted", "block_params_inserted");

enum class PromoteRemark : u32 {
  SlotRedefined,
  SlotEscapes,
  SlotVolatile,
  SlotMixedClasses,
  SlotMixedSizes,
  SlotExtendsFloat,
  SlotNeverStored,
  MaybeUninitialized,
  Count,
};

// Indexed by PromoteRemark. The argument is the slot's printed name.
inline constexpr auto promote_remark_infos = std::to_array<remarks::RemarkInfo>({
    {remarks::RemarkType::Missed, "SlotRedefined", "%{} stays in memory because it has more than one definition"},
    {remarks::RemarkType::Missed, "SlotEscapes",
     "%{} stays in memory because an instruction uses its address other than to load or store through it"},
    {remarks::RemarkType::Missed, "SlotVolatile", "%{} stays in memory because it has a volatile access"},
    {remarks::RemarkType::Missed, "SlotMixedClasses",
     "%{} stays in memory because its stores write values of different classes"},
    {remarks::RemarkType::Missed, "SlotMixedSizes", "%{} stays in memory because its accesses differ in size"},
    {remarks::RemarkType::Missed, "SlotExtendsFloat",
     "%{} stays in memory because a load extends its stored floating-point value"},
    {remarks::RemarkType::Analysis, "SlotNeverStored", "%{} is read but never stored to"},
    {remarks::RemarkType::Analysis, "MaybeUninitialized", "%{} may be read before it is stored to"},
});
static_assert(promote_remark_infos.size() == std::to_underlying(PromoteRemark::Count),
              "promote: give every PromoteRemark an entry");

// Turns each qualifying stack slot into temporaries, after QBE's promote and LLVM's mem2reg. A load reads undef on a
// path with no earlier store. If any slot qualifies, rewrites the function into SSA form, and throws std::runtime_error
// if some path reads a temporary before any definition.
void promote(Function &fn, const Module &module, PassContext &context);

} // namespace pepp::tc::tac
