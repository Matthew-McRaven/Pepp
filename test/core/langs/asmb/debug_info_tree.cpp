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

#include "core/langs/asmb/debug_info_tree.hpp"
#include <catch/catch.hpp>
#include <utility>
#include <variant>
#include <vector>
#include "core/compile/symbol/entry.hpp"
#include "core/compile/symbol/leaf_table.hpp"

using namespace pepp::bts;
using namespace pepp::tc;

TEST_CASE("Addresses of lexical blocks", "[scope:core][scope:core.langs][kind:unit][arch:*]") {
  using enum Tags;
  using enum AttributeNames;
  pepp::core::symbol::LeafTable symbols(2);
  const auto symbol = symbols.define("f");
  DebugInfoTree tree;
  const auto function = tree.append_child(tree.root(), DW_TAG_subprogram);
  const auto outer = tree.append_child(function, DW_TAG_lexical_block);
  const auto inner = tree.append_child(outer, DW_TAG_lexical_block);
  const auto empty = tree.append_child(function, DW_TAG_lexical_block);
  const auto scope = [](DebugInfoTreeID entry) { return support::DebugScopeID{entry.value}; };
  // The outer block covers the line of unknown scope at 0x19, but not the one at 0x1F, before a line of the function.
  const std::vector<asmb::detail::SizedFunction> functions{{.symbol = symbol.get(),
                                                            .size = 0x16,
                                                            .lines = {},
                                                            .object_offsets = {},
                                                            .scopes = {{scope(function), {0x10, 0x12}},
                                                                       {scope(outer), {0x13, 0x15}},
                                                                       {scope(inner), {0x16, 0x18}},
                                                                       {scope(outer), {0x1A, 0x1B}},
                                                                       {scope(inner), {0x1C, 0x1E}},
                                                                       {scope(function), {0x20, 0x22}},
                                                                       {scope(outer), {0x23, 0x25}}}}};
  asmb::DebugFileTable files({});
  tree = asmb::detail::resolve_values(std::move(tree), symbols, functions, files);

  const auto ranges_of = [&](DebugInfoTreeID block) {
    REQUIRE(tree[block].attributes.size() == 1);
    CHECK(tree[block].attributes[0].specification.name == DW_AT_ranges);
    return std::get<RangeList>(tree[block].attributes[0].value).ranges;
  };
  CHECK(ranges_of(outer) == std::vector<pepp::core::Interval<u64>>{{0x13, 0x1E}, {0x23, 0x25}});
  CHECK(ranges_of(inner) == std::vector<pepp::core::Interval<u64>>{{0x16, 0x18}, {0x1C, 0x1E}});
  CHECK(tree[empty].attributes.empty());
}
