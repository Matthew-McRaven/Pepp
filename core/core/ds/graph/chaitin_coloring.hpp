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

#include <span>
#include <vector>
#include "core/ds/graph/undirected_graph.hpp"
#include "core/integers.h"

namespace pepp {

// Returns a color for each node, numbered from zero, with no two neighbors sharing one. Colors in the order of SDCC's
// chaitin_salloc. `hints` is indexed by node, and lists the nodes whose color it prefers, best first (biased coloring).
std::vector<u32> chaitin_coloring(const UndirectedGraph &graph, std::span<const std::vector<u32>> hints);

} // namespace pepp
