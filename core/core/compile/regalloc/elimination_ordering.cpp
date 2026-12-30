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
 * Portions of this file are derived from SDCC's SDCCtree_dec.hpp under the GNU General Public License, version 2 or
 * later.
 *
 * Philipp Klaus Krause, philipp@informatik.uni-frankfurt.de, pkk@spth.de, 2010 - 2011
 *
 * (c) 2010-2011 Goethe-Universität Frankfurt
 */

#include "core/compile/regalloc/elimination_ordering.hpp"
#include <algorithm>
#include <numeric>
#include <span>
#include <utility>

namespace pepp::tc::regalloc {

namespace {
// Thorup's algorithm E. Takes the highest target or neighbor of each vertex, or the vertex itself, and returns a graph
// with an edge from the last vertex of each maximal chain to its first.
bts::VecGraph<u32> maximal_chains(std::span<const u32> highest) {
  struct Chain {
    u32 first, last;
  };
  // A stack of the open chains. The bottom one is a sentinel ending past the last vertex, so no vertex closes it.
  std::vector<Chain> chains{{0, static_cast<u32>(highest.size())}};
  std::vector<std::pair<u32, u32>> edges;
  const auto close = [&] {
    edges.emplace_back(chains.back().last, chains.back().first);
    chains.pop_back();
  };
  for (u32 vertex = 0; vertex < highest.size(); ++vertex)
    if (const u32 last = highest[vertex]; last != vertex) {
      while (chains.back().last <= vertex) close();
      u32 first = vertex;
      // Extend the new chain back over each open chain ending inside it.
      while (last >= chains.back().last && chains.back().last > first) {
        first = chains.back().first;
        chains.pop_back();
      }
      chains.push_back({first, last});
    }
  // Close the chains still open, since each is maximal too. Thorup's paper omits this step.
  while (chains.size() > 1) close();
  return bts::VecGraph<u32>(highest.size(), edges);
}

// Thorup's algorithm D. Visits the vertices from the last to the first, listing each and then the first vertex of every
// maximal chain ending there. Lists each vertex once.
std::vector<u32> reverse_elimination_ordering(const bts::VecGraph<u32> &both, const bts::VecGraph<u32> &jumps) {
  std::vector<u32> ret;
  std::vector<bool> listed(both.size());
  const auto list = [&](u32 vertex) {
    if (listed[vertex]) return;
    listed[vertex] = true;
    ret.push_back(vertex);
  };
  for (u32 vertex = static_cast<u32>(both.size()); vertex-- > 0;) {
    list(vertex);
    for (const u32 first : both.successors(vertex)) list(first);
    for (const u32 first : jumps.successors(vertex)) list(first);
  }
  return ret;
}
} // namespace

std::vector<u32> thorup_elimination_ordering(const bts::VecGraph<u32> &cfg) {
  // Indexed by vertex. The highest target of the vertex's forward jumps, or the vertex itself.
  std::vector<u32> jumps(cfg.size());
  std::iota(jumps.begin(), jumps.end(), u32{0});
  // The highest vertex that a jump in either direction joins to the vertex, or the vertex itself.
  std::vector<u32> both = jumps;
  for (u32 from = 0; from < cfg.size(); ++from)
    for (const u32 to : cfg.successors(from))
      if (to != from + 1) {
        both.at(to) = std::max(both.at(to), from);
        both[from] = std::max(both[from], to);
        jumps[from] = std::max(jumps[from], to);
      }
  std::vector<u32> ret = reverse_elimination_ordering(maximal_chains(both), maximal_chains(jumps));
  // SDCC's caller walks this ordering backwards, so we reverse it here.
  std::ranges::reverse(ret);
  return ret;
}

} // namespace pepp::tc::regalloc
