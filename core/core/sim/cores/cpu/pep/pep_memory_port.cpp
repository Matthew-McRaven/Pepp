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
#include <algorithm>

namespace pep::uarch {
namespace {
const Operation data_op{Operation::Type::Standard, Operation::Kind::data};

constexpr u8 mara_offset = one_byte_hidden[0].offset, marb_offset = one_byte_hidden[1].offset;
constexpr u8 mdr_offset = one_byte_hidden[2].offset;
constexpr u8 mdre_offset = two_byte_hidden[2].offset, mdro_offset = two_byte_hidden[3].offset;
// MemoryPort::read_mar serves both widths.
static_assert(mara_offset == two_byte_hidden[0].offset && marb_offset == two_byte_hidden[1].offset);

u8 hidden_size(std::span<const BankRegister> registers) {
  u8 ret = 0;
  for (const auto &reg : registers) ret = std::max<u8>(ret, reg.offset + reg.byte_width);
  return ret;
}

Dense make_hidden(const Description &desc) {
  auto cfg = Dense::Configuration{Device::Configuration{.basename = "hidden", .fullname = "/hidden"}};
  cfg.span = AddressSpan(0, hidden_size(desc.hidden) - 1), cfg.fill = 0, cfg.id = {};
  return Dense(cfg);
}

// Advance to the next memory cycle, wrapping the last cycle to 1.
u8 next_memory_cycle(u8 cycle, u8 memory_cycles) { return (cycle % memory_cycles) + 1; }
} // namespace

MemoryPort::MemoryPort(const Description &desc) : _memory_cycles(desc.memory_cycles), _hidden(make_hidden(desc)) {}

void MemoryPort::reset() {
  _cycle = 0;
  _hidden.clear(0);
}

u8 MemoryPort::read_hidden(u8 offset) const {
  u8 ret = 0;
  (void)_hidden.read(offset, {&ret, 1}, data_op);
  return ret;
}

void MemoryPort::write_hidden(u8 offset, u8 value) { (void)_hidden.write(offset, {&value, 1}, data_op); }

u16 MemoryPort::read_mar() const { return (read_hidden(mara_offset) << 8) | read_hidden(marb_offset); }

void MemoryPort::run_transaction(const ControlWord &code, u16 mar, std::span<u8> buffer, Target &memory) {
  const bool write = code.get(Signal::MemWrite), read = code.get(Signal::MemRead);
  if (!write && !read) {
    _cycle = 0;
    return;
  }
  if (_cycle == _memory_cycles - 1) {
    if (write) (void)memory.write(mar, bits::span<const u8>(buffer.data(), buffer.size()), data_op);
    else (void)memory.read(mar, bits::span<u8>(buffer.data(), buffer.size()), data_op);
  }
  _cycle = next_memory_cycle(_cycle, _memory_cycles);
}

void MemoryPort::latch_mdr(u8 offset, u8 mux, u8 c_bus, u8 memory_byte, CycleStatus &status) {
  if (mux == 1) {
    // TODO: confirm that ChangedData applies after the first memory cycle.
    if (_cycle > 1) status = CycleStatus::ChangedData;
    write_hidden(offset, c_bus);
  } else if (_cycle == _memory_cycles) write_hidden(offset, memory_byte);
  else status = CycleStatus::MemoryTooSoon;
}

OneBytePort::OneBytePort(const Description &desc) : MemoryPort(desc) {}

u8 OneBytePort::amux_input(const ControlWord &) const { return read_hidden(mdr_offset); }

CycleStatus OneBytePort::clock(const ControlWord &code, u8 a, u8 b, u8 c_bus, Target &memory) {
  auto status = CycleStatus::Ok;
  u8 buffer[1] = {read_hidden(mdr_offset)};
  run_transaction(code, read_mar(), buffer, memory);

  if (code.get(Signal::MARCk)) {
    if (_cycle != 0) status = CycleStatus::ChangedAddress;
    else write_hidden(mara_offset, a), write_hidden(marb_offset, b);
  }
  if (code.get(Signal::MDRCk)) latch_mdr(mdr_offset, code.get(Signal::MDRMux), c_bus, buffer[0], status);
  return status;
}

TwoBytePort::TwoBytePort(const Description &desc) : MemoryPort(desc) {}

u8 TwoBytePort::amux_input(const ControlWord &code) const {
  return read_hidden(code.get(Signal::EOMux) == 0 ? mdre_offset : mdro_offset);
}

CycleStatus TwoBytePort::clock(const ControlWord &code, u8 a, u8 b, u8 c_bus, Target &memory) {
  auto status = CycleStatus::Ok;
  const u8 mdre = read_hidden(mdre_offset), mdro = read_hidden(mdro_offset);
  // A word bus transfers aligned pairs.
  const u16 mar = read_mar() & ~0x01;
  u8 buffer[2] = {mdre, mdro};
  run_transaction(code, mar, buffer, memory);

  if (code.get(Signal::MARCk)) {
    if (_cycle != 0) status = CycleStatus::ChangedAddress;
    else if (code.get(Signal::MARMux) == 0) write_hidden(mara_offset, mdre), write_hidden(marb_offset, mdro);
    else write_hidden(mara_offset, a), write_hidden(marb_offset, b);
  }
  if (code.get(Signal::MDRECk)) latch_mdr(mdre_offset, code.get(Signal::MDREMux), c_bus, buffer[0], status);
  if (code.get(Signal::MDROCk)) latch_mdr(mdro_offset, code.get(Signal::MDROMux), c_bus, buffer[1], status);
  return status;
}

std::unique_ptr<MemoryPort> make_memory_port(const Description &desc) {
  if (desc.data_bus_bytes == 1) return std::make_unique<OneBytePort>(desc);
  else if (desc.data_bus_bytes == 2) return std::make_unique<TwoBytePort>(desc);
  return nullptr;
}
} // namespace pep::uarch
