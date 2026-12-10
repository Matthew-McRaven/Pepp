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
#include <span>
#include "core/arch/pepx/uarch/pep_uarch.hpp"
#include "core/integers.h"
#include "core/sim/api/memory.hpp"
#include "core/sim/memory/ram/dense.hpp"

namespace pep::uarch {
// Outcome of one microcode cycle, stored in HiddenRegister::CycleStatus. Values after Ok stop the CPU.
enum class CycleStatus : u8 { Ok = 0, ChangedAddress, ChangedData, MemoryTooSoon };

// The memory interface for the datapath to the data bus. MAR, the MDRs, and the memory cycle are stored in the hidden
// bank.
class MemoryPort {
public:
  virtual ~MemoryPort() = default;
  // The byte on AMux's 0 input.
  virtual u8 amux_input(const ControlWord &code, const Dense &hidden) const = 0;
  // Run this cycle's share of a memory transaction, then latch MAR and the MDRs from pre-edge values.
  virtual CycleStatus clock(const ControlWord &code, u8 a, u8 b, u8 c_bus, Dense &hidden, Target &memory) = 0;

protected:
  // Memory and hidden-bank accesses use op, so that the trace records them for the CPU.
  MemoryPort(const Description &desc, const Operation &op);
  // Advance the bus' FSM by once cycle. Buffer points to data registers which are read or written, depending on bus
  // action. Advance the transaction. Access memory through buffer on the cycle before the last memory cycle.
  void run_transaction(const ControlWord &code, u16 mar, std::span<u8> buffer, Dense &hidden, Target &memory);
  // Latch an MDR from c_bus if mux is 1, otherwise from memory_byte. On a premature latch, set status.
  void latch_mdr(HiddenRegister mdr, u8 mux, u8 c_bus, u8 memory_byte, Dense &hidden, CycleStatus &status);
  // Total cycles required to complete a single memory transaction.
  u8 _memory_cycles;
  Operation _op;
};

class OneBytePort final : public MemoryPort {
public:
  OneBytePort(const Description &desc, const Operation &op);
  u8 amux_input(const ControlWord &code, const Dense &hidden) const override;
  CycleStatus clock(const ControlWord &code, u8 a, u8 b, u8 c_bus, Dense &hidden, Target &memory) override;
};

class TwoBytePort final : public MemoryPort {
public:
  TwoBytePort(const Description &desc, const Operation &op);
  u8 amux_input(const ControlWord &code, const Dense &hidden) const override;
  CycleStatus clock(const ControlWord &code, u8 a, u8 b, u8 c_bus, Dense &hidden, Target &memory) override;
};

// Returns nullptr if no port matches desc.data_bus_bytes.
std::unique_ptr<MemoryPort> make_memory_port(const Description &desc, const Operation &op);
} // namespace pep::uarch
