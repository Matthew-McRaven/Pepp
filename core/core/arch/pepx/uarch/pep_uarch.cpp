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
#include "core/arch/pepx/uarch/pep_uarch.hpp"
#include <algorithm>
#include "core/arch/pepx/uarch/pep10.hpp"
#include "core/arch/pepx/uarch/pep9.hpp"
#include "core/ds/string_compare.hpp"

const pep::uarch::SignalDefinition *pep::uarch::find_signal(const Description &desc, std::string_view name) {
  for (const auto &row : desc.controls)
    if (pepp::bts::ci_eq{}(row.name, name)) return &row;
  return nullptr;
}

const pep::uarch::SignalDefinition *pep::uarch::find_signal(const Description &desc, Signal signal) {
  for (const auto &row : desc.controls)
    if (row.signal == signal) return &row;
  return nullptr;
}

const pep::uarch::BankRegister *pep::uarch::find_register(std::span<const BankRegister> registers,
                                                          std::string_view name) {
  for (const auto &row : registers)
    if (pepp::bts::ci_eq{}(row.name, name)) return &row;
  return nullptr;
}

std::optional<u8> pep::uarch::find_status_bit(const Description &desc, std::string_view name) {
  for (std::size_t index = 0; index < desc.status_bits.size(); index++)
    if (pepp::bts::ci_eq{}(desc.status_bits[index], name)) return static_cast<u8>(index);
  return std::nullopt;
}

const pep::uarch::Description *pep::uarch::datapath_of(ISA isa, u8 data_bus_bytes) {
  if (data_bus_bytes != 1 && data_bus_bytes != 2) return nullptr;
  const bool one_byte = data_bus_bytes == 1;
  switch (isa) {
  case ISA::Pep9: return one_byte ? &pep9::one_byte_datapath : &pep9::two_byte_datapath;
  case ISA::Pep10: return one_byte ? &pep10::one_byte_datapath : &pep10::two_byte_datapath;
  case ISA::Pep8: return nullptr;
  }
  return nullptr;
}

u8 pep::uarch::bank_bytes(std::span<const BankRegister> registers) {
  u8 ret = 0;
  for (const auto &reg : registers) ret = std::max<u8>(ret, reg.offset + reg.byte_width);
  return ret;
}

u8 pep::uarch::first_constant_offset(std::span<const BankRegister> registers) {
  for (const auto &reg : registers)
    if (reg.constant) return reg.offset;
  return bank_bytes(registers);
}
