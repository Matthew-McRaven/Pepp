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
#include "core/compile/pass.hpp"
#include <algorithm>
#include <array>
#include <utility>
#include "core/math/bitmanip/enums.hpp"

namespace pepp::tc {
namespace {

struct PassName {
  Pass pass;
  std::string_view name;
};

constexpr std::array pass_names{
    PassName{Pass::Input, "input"},
    PassName{Pass::BuildSSA, "ssa"},
    PassName{Pass::BuildTAC, "tac"},
    PassName{Pass::CoalesceStackSlots, "coalesce"},
    PassName{Pass::EliminateRedundantLoads, "loadopt"},
    PassName{Pass::ExpandLibcalls, "expand_libcalls"},
    PassName{Pass::GlobalCodeMotion, "gcm"},
    PassName{Pass::GlobalValueNumbering, "gvn"},
    PassName{Pass::Inline, "inline"},
    PassName{Pass::LowerSwitches, "lowerswitch"},
    PassName{Pass::PlaceBlocks, "place_blocks"},
    PassName{Pass::Promote, "promote"},
    PassName{Pass::RemoveUnreachableBlocks, "remove_unreachable_blocks"},
    PassName{Pass::ScalarReplacementOfAggregates, "sroa"},
    PassName{Pass::SimplifyCFG, "simplcfg"},
    PassName{Pass::SimplifyJumps, "simpljmp"},
    PassName{Pass::SinkAddresses, "sink_addresses"},
    PassName{Pass::StrengthReduction, "strength_reduction"},
    PassName{Pass::TailRecursionElimination, "tail_recursion_elimination"},
};
static_assert(bits::in_enum_order(pass_names, &PassName::pass));
static_assert(pass_names.size() == std::to_underlying(Pass::Count));

} // namespace

std::string_view pass_name(Pass pass) noexcept {
  const auto index = static_cast<std::size_t>(pass);
  return index < pass_names.size() ? pass_names[index].name : "<<UNKNOWN PASS>>";
}

std::optional<Pass> find_pass(std::string_view name) noexcept {
  const auto it = std::ranges::find(pass_names, name, &PassName::name);
  if (it == pass_names.end()) return std::nullopt;
  return it->pass;
}

} // namespace pepp::tc
