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

#include <array>
#include <memory>
#include <tuple>
#include "core/sim/debugger/trace_device.hpp"
#include "core/sim/memory/ram/dense.hpp"
#include "core/sim/system.hpp"

inline const Operation app(Operation::Type::Application, Operation::Kind::data);

inline Dense::Configuration ram_configuration(AddressSpan span = AddressSpan(0x0000, 0xffff)) {
  return {Device::Configuration{.basename = "memory", .compatible = Dense::compatible}, 0x00, span};
}

inline auto make_system(AddressSpan span = AddressSpan(0x0000, 0xffff)) {
  System::Configuration root_cfg{{.basename = "/", .compatible = System::compatible}};
  auto system = std::make_unique<System>(root_cfg);
  auto *mem = system->make_device<Dense>(ram_configuration(span));
  system->initialize();
  return std::make_tuple(std::move(system), mem);
}

// Returns a system, its RAM and its trace buffer. Callers must enable the tracing of the RAM.
inline auto make_traced_system(size_t ring_size) {
  System::Configuration root_cfg{{.basename = "/", .compatible = System::compatible}};
  trace::BufferDevice::Configuration tb_cfg{Device::Configuration{.basename = "trace"}, ring_size};
  auto system = std::make_unique<System>(root_cfg);
  auto *mem = system->make_device<Dense>(ram_configuration());
  auto *tbdev = system->make_device<trace::BufferDevice>(tb_cfg);
  system->initialize();
  return std::make_tuple(std::move(system), mem, tbdev);
}

// The code under test uses memcpy_endian, so these helpers order the bytes by hand.
inline u16 peek_be(Target *mem, Address at) {
  std::array<u8, 2> bytes{};
  mem->read(at, {bytes.data(), bytes.size()}, app);
  return (u16)(((u16)bytes[0] << 8) | bytes[1]);
}
inline void poke_be(Target *mem, Address at, u16 v) {
  const std::array<u8, 2> bytes{(u8)(v >> 8), (u8)(v & 0xFF)};
  mem->write(at, {bytes.data(), bytes.size()}, app);
}
inline u16 peek_le(Target *mem, Address at) {
  std::array<u8, 2> bytes{};
  mem->read(at, {bytes.data(), bytes.size()}, app);
  return (u16)(((u16)bytes[1] << 8) | bytes[0]);
}
inline void poke_le(Target *mem, Address at, u16 v) {
  const std::array<u8, 2> bytes{(u8)(v & 0xFF), (u8)(v >> 8)};
  mem->write(at, {bytes.data(), bytes.size()}, app);
}

// Exposes a register stored in RAM, and returns its reference.
inline RegisterScan::RegisterRef expose(System &sys, Dense &mem, const char *name, u8 byte_width, Address at,
                                        bits::Order order = bits::Order::BigEndian) {
  RegisterScan::Register r{};
  r.order = order;
  r.byte_width = byte_width;
  r.guest_access = RegisterScan::Register::ReadWrite;
  r.target = mem.id();
  r.loc = at;
  r.name = name;
  sys.register_scan()->expose(r);
  return *sys.register_scan()->find(name);
}
