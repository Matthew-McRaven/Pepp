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
#include <algorithm>
#include <string>
#include <string_view>
#include <variant>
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

u8 bank_bytes(std::span<const RegisterScan::Register> rows) {
  u8 ret = 0;
  for (const auto &row : rows)
    ret = std::max<u8>(ret, static_cast<u8>(std::get<Address>(row.loc) + row.byte_width));
  return ret;
}

std::vector<RegisterScan::Register> bank_rows(std::span<const BankRegister> registers) {
  std::vector<SR> ret;
  for (const auto &reg : registers) {
    auto row = make_row(reg.name, reg.offset, reg.byte_width, SR::Visibility::Architectural);
    if (reg.constant) row.guest_access = row.host_access = SR::Access::Read;
    ret.push_back(std::move(row));
  }
  return ret;
}

std::vector<RegisterScan::Register> csr_rows() {
  using F = SR::Field;
  auto row = make_row("NZVCS", 0, 1, SR::Visibility::Architectural);
  for (const auto &[bit, name] : {std::pair{StatusPosition::N, "N"}, std::pair{StatusPosition::Z, "Z"},
                                  std::pair{StatusPosition::V, "V"}, std::pair{StatusPosition::C, "C"},
                                  std::pair{StatusPosition::S, "S"}})
    row.fields.push_back(F{.bit_offset = std::to_underlying(bit), .bit_width = 1, .name = name});
  return {std::move(row)};
}

std::vector<RegisterScan::Register> hidden_rows(std::span<const BankRegister> hidden) {
  std::vector<SR> ret;
  for (const auto &reg : hidden)
    ret.push_back(make_row(reg.name, reg.offset, reg.byte_width, SR::Visibility::Microarchitectural));
  ret.push_back(
      make_row("MicroPC", std::to_underlying(Hidden::MicroPC), sizeof(u16), SR::Visibility::Microarchitectural));
  ret.push_back(make_row("MemoryCycle", std::to_underlying(Hidden::MemoryCycle), 1, SR::Visibility::Internal));
  return ret;
}
} // namespace pep::uarch
