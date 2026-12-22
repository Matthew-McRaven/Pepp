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

#include <vector>
#include "core/ds/graph/vec_graph.hpp"
#include "core/integers.h"

namespace pepp::tc::ralloc {

// Returns every node of a control flow graph, in the order to eliminate them. Uses Thorup's heuristic, which gives a
// tree decomposition with small bags for structured code (Mikkel Thorup, "All Structured Programs have Small Tree-Width
// and Good Register Allocation", Appendix A). Nodes must follow layout order, since the heuristic treats an edge from
// node i to node i + 1 as falling through and skips it. Every edge must target a node.
std::vector<u32> thorup_elimination_ordering(const VecGraph<u32> &cfg);

} // namespace pepp::tc::ralloc
