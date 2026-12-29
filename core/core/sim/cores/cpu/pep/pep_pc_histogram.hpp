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
#include <cstddef>
#include <memory>
#include <span>
#include <vector>
#include "core/integers.h"
#include "core/sim/cores/cpu/pep/pep_trace_replay.hpp"
#include "core/sim/debugger/tvm_tracebuffer.hpp"

class PepISA3CPU;

// The number of times a CPU executed the instruction at each address.
class PepPCHistogram {
public:
  // Construct before the CPU records the first instruction you add.
  PepPCHistogram(const PepISA3CPU &cpu, tvm::TraceBuffer &tb, std::shared_ptr<pepp::bts::BufferManager> mgr);

  // Add ranges in recording order, with no gaps.
  void add(const tvm::TraceBuffer::CursorRange &range);
  // Indexed by address.
  std::span<const u64> counts() const { return _counts; }

private:
  PepTraceReplay _replay;
  std::vector<u64> _counts = std::vector<u64>(std::size_t{1} << 16);
};
