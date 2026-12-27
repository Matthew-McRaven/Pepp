/*
 * Copyright (c) 2026 J. Stanley Warford, Matthew McRaven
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
#include <memory>
#include "core/ds/prefix_histogram.hpp"
#include "core/ds/sliding_window.hpp"
#include "core/integers.h"
#include "core/sim/debugger/tvm_interpreter.hpp"
#include "core/sim/debugger/tvm_tracebuffer.hpp"

class PepISA3CPU;
namespace pep {
struct ISADescription;
}

// The count of each opcode sequence executed by a CPU, overlaps included. A control transfer ends a sequence.
class PepInstructionHistogram {
public:
  // Construct before the CPU records the first instruction you add, since the trace holds only XOR deltas of IS.
  PepInstructionHistogram(const PepISA3CPU &cpu, tvm::TraceBuffer &tb, std::shared_ptr<pepp::bts::BufferManager> mgr,
                          u32 max_length);

  // Add ranges in recording order, with no gaps. Throws std::runtime_error if replaying a record stops the machine.
  void add(const tvm::TraceBuffer::CursorRange &range);
  // Each sequence is in execution order.
  const pepp::bts::PrefixHistogram<u32> &histogram() const { return _histogram; }

private:
  const pep::ISADescription &_isa;
  tvm::Interpreter _interpreter;
  pepp::bts::SlidingWindow<u32> _window;
  pepp::bts::PrefixHistogram<u32> _histogram;
};
