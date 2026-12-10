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
#include "core/sim/cores/cpu/pep/pep_register_rows.hpp"
#include <string>
#include <string_view>
#include <utility>

namespace pep::uarch {
namespace {
using SR = RegisterScan::Register;

SR make_row(std::string_view name, u8 offset, u8 byte_width, SR::Visibility visibility) {
  return SR{.byte_width = byte_width,
            .visibility = visibility,
            .order = bits::Order::BigEndian,
            .name = std::string(name),
            .loc = Address{offset}};
}
} // namespace

std::vector<RegisterScan::Register> bank_rows() {
  std::vector<SR> ret;
  for (const auto reg : bank_registers) {
    const u8 offset = std::to_underlying(reg);
    auto row = make_row(name_of(reg), offset, byte_width(reg), SR::Visibility::Architectural);
    if (offset >= first_constant_offset) row.guest_access = row.host_access = SR::Access::Read;
    ret.push_back(std::move(row));
  }
  return ret;
}

std::vector<RegisterScan::Register> hidden_rows(u8 data_bus_bytes) {
  std::vector<SR> ret;
  for (const auto regs : {hidden_registers(data_bus_bytes), std::span<const HiddenRegister>(hidden_state)}) {
    for (const auto reg : regs) {
      using enum SR::Visibility;
      const bool internal = reg == HiddenRegister::MemoryCycle || reg == HiddenRegister::CycleStatus;
      const auto visibility = internal ? Internal : Microarchitectural;
      ret.push_back(make_row(name_of(reg, data_bus_bytes), std::to_underlying(reg), byte_width(reg), visibility));
    }
  }
  return ret;
}

RegisterScan::Register status_row() {
  std::string name;
  for (const auto &bit : status_bit_definitions) name += bit.name;
  auto row = make_row(name, 0, 1, SR::Visibility::Architectural);
  for (const auto &bit : status_bit_definitions)
    row.fields.push_back(
        SR::Field{.bit_offset = std::to_underlying(bit.position), .bit_width = 1, .name = std::string(bit.name)});
  return row;
}
} // namespace pep::uarch
