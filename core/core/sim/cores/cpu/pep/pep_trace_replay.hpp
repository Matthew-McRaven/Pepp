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
#include <memory>
#include "core/integers.h"
#include "core/sim/debugger/tvm_interpreter.hpp"
#include "core/sim/debugger/tvm_tracebuffer.hpp"

class PepISA3CPU;

// Copies of a CPU's IS and PC, updated by replaying its trace.
class PepTraceReplay {
public:
  // Construct before the CPU records the first instruction you replay, since the trace holds only register deltas.
  PepTraceReplay(const PepISA3CPU &cpu, tvm::TraceBuffer &tb, std::shared_ptr<pepp::bts::BufferManager> mgr);

  // Throws std::runtime_error if the record stops the machine.
  void run(tvm::ProgramLocation record);
  u8 read_is() const;
  // The address of the next instruction.
  u16 read_pc() const;

private:
  tvm::Interpreter _interpreter;
};
