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

#include "core/sim/cores/cpu/pep/pep_pc_histogram.hpp"
#include <utility>

PepPCHistogram::PepPCHistogram(const PepISA3CPU &cpu, tvm::TraceBuffer &tb,
                               std::shared_ptr<pepp::bts::BufferManager> mgr)
    : _replay(cpu, tb, std::move(mgr)) {}

void PepPCHistogram::add(const tvm::TraceBuffer::CursorRange &range) {
  for (const auto record : range) {
    // Replaying a record moves PC to the next instruction, so count the address first.
    ++_counts[_replay.read_pc()];
    _replay.run(record);
  }
}
