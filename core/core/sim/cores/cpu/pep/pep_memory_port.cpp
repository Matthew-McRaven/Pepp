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
#include "core/sim/cores/cpu/pep/pep_memory_port.hpp"
#include "core/sim/cores/cpu/pep/pep_hidden.hpp"

namespace pep::uarch {
namespace {
u16 read_mar(const Dense &hidden, const Operation &op) {
  return (read_hidden(hidden, HiddenRegister::MARA, op) << 8) | read_hidden(hidden, HiddenRegister::MARB, op);
}

// Advance to the next memory cycle, wrapping the last cycle to 1.
u8 next_memory_cycle(u8 cycle, u8 memory_cycles) { return (cycle % memory_cycles) + 1; }
} // namespace

MemoryPort::MemoryPort(const Description &desc, const Operation &op) : _memory_cycles(desc.memory_cycles), _op(op) {}

void MemoryPort::run_transaction(const ControlWord &code, u16 mar, std::span<u8> buffer, Dense &hidden,
                                 Target &memory) {
  const bool write = code.get(Signal::MemWrite), read = code.get(Signal::MemRead);
  if (!write && !read) {
    write_hidden(hidden, HiddenRegister::MemoryCycle, 0, _op);
    return;
  }
  const u8 cycle = read_hidden(hidden, HiddenRegister::MemoryCycle, _op);
  if (cycle == _memory_cycles - 1) {
    if (write) (void)memory.write(mar, bits::span<const u8>(buffer.data(), buffer.size()), _op);
    else (void)memory.read(mar, bits::span<u8>(buffer.data(), buffer.size()), _op);
  }
  write_hidden(hidden, HiddenRegister::MemoryCycle, next_memory_cycle(cycle, _memory_cycles), _op);
}

void MemoryPort::latch_mdr(HiddenRegister mdr, u8 mux, u8 c_bus, u8 memory_byte, Dense &hidden, CycleStatus &status) {
  const u8 cycle = read_hidden(hidden, HiddenRegister::MemoryCycle, _op);
  if (mux == 1) {
    // TODO: confirm that ChangedData applies after the first memory cycle.
    if (cycle > 1) status = CycleStatus::ChangedData;
    write_hidden(hidden, mdr, c_bus, _op);
  } else if (cycle == _memory_cycles) write_hidden(hidden, mdr, memory_byte, _op);
  else status = CycleStatus::MemoryTooSoon;
}

OneBytePort::OneBytePort(const Description &desc, const Operation &op) : MemoryPort(desc, op) {}

u8 OneBytePort::amux_input(const ControlWord &, const Dense &hidden) const {
  return read_hidden(hidden, HiddenRegister::MDR, _op);
}

CycleStatus OneBytePort::clock(const ControlWord &code, u8 a, u8 b, u8 c_bus, Dense &hidden, Target &memory) {
  auto status = CycleStatus::Ok;
  u8 buffer[1] = {read_hidden(hidden, HiddenRegister::MDR, _op)};
  run_transaction(code, read_mar(hidden, _op), buffer, hidden, memory);

  if (code.get(Signal::MARCk)) {
    if (read_hidden(hidden, HiddenRegister::MemoryCycle, _op) != 0) status = CycleStatus::ChangedAddress;
    else write_hidden(hidden, HiddenRegister::MARA, a, _op), write_hidden(hidden, HiddenRegister::MARB, b, _op);
  }
  if (code.get(Signal::MDRCk))
    latch_mdr(HiddenRegister::MDR, code.get(Signal::MDRMux), c_bus, buffer[0], hidden, status);
  return status;
}

TwoBytePort::TwoBytePort(const Description &desc, const Operation &op) : MemoryPort(desc, op) {}

u8 TwoBytePort::amux_input(const ControlWord &code, const Dense &hidden) const {
  return read_hidden(hidden, code.get(Signal::EOMux) == 0 ? HiddenRegister::MDRE : HiddenRegister::MDRO, _op);
}

CycleStatus TwoBytePort::clock(const ControlWord &code, u8 a, u8 b, u8 c_bus, Dense &hidden, Target &memory) {
  static constexpr auto addr_mask = ~0x01;
  auto status = CycleStatus::Ok;
  const u8 mdre = read_hidden(hidden, HiddenRegister::MDRE, _op), mdro = read_hidden(hidden, HiddenRegister::MDRO, _op);
  // A word bus transfers aligned pairs.
  const u16 mar = read_mar(hidden, _op) & addr_mask;
  u8 buffer[2] = {mdre, mdro};
  run_transaction(code, mar, buffer, hidden, memory);

  if (code.get(Signal::MARCk)) {
    if (read_hidden(hidden, HiddenRegister::MemoryCycle, _op) != 0) status = CycleStatus::ChangedAddress;
    else if (code.get(Signal::MARMux) == 0)
      write_hidden(hidden, HiddenRegister::MARA, mdre, _op), write_hidden(hidden, HiddenRegister::MARB, mdro, _op);
    else write_hidden(hidden, HiddenRegister::MARA, a, _op), write_hidden(hidden, HiddenRegister::MARB, b, _op);
  }
  if (code.get(Signal::MDRECk))
    latch_mdr(HiddenRegister::MDRE, code.get(Signal::MDREMux), c_bus, buffer[0], hidden, status);
  if (code.get(Signal::MDROCk))
    latch_mdr(HiddenRegister::MDRO, code.get(Signal::MDROMux), c_bus, buffer[1], hidden, status);
  return status;
}

std::unique_ptr<MemoryPort> make_memory_port(const Description &desc, const Operation &op) {
  if (desc.data_bus_bytes == 1) return std::make_unique<OneBytePort>(desc, op);
  else if (desc.data_bus_bytes == 2) return std::make_unique<TwoBytePort>(desc, op);
  return nullptr;
}
} // namespace pep::uarch
