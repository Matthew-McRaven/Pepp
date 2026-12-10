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
#include <catch.hpp>
#include "core/arch/pepx/uarch/pep10.hpp"
#include "core/arch/pepx/uarch/pep9.hpp"

TEST_CASE("Pep/10 changes exactly one bank register constant from Pep/9",
          "[scope:core][scope:core.arch][kind:unit][arch:pep9][arch:pep10]") {
  int differing = 0;
  for (std::size_t index = 0; index < pep::pep9::bank_registers.size(); index++)
    if (pep::pep9::bank_registers[index].constant != pep::pep10::bank_registers[index].constant) differing++;
  CHECK(differing == 1);
}

TEST_CASE("Pep microarchitecture lookups", "[scope:core][scope:core.arch][kind:unit][arch:pep10]") {
  using namespace pep::uarch;
  const auto &datapath = pep::pep10::two_byte_datapath;
  // Names match case-insensitively, and only within their own datapath.
  CHECK(find_signal(datapath, "mdreck") == &datapath.controls.back());
  CHECK(find_signal(pep::pep10::one_byte_datapath, "MDRECk") == nullptr);
  CHECK(find_signal(pep::pep10::one_byte_datapath, Signal::EOMux) == nullptr);
  CHECK(find_register(datapath.hidden, "mdro") == &datapath.hidden.back());
  CHECK(find_status_bit(datapath, "s") == static_cast<u8>(datapath.status_bits.size() - 1));

  ControlWord word;
  word.set(Signal::ALU, 15);
  CHECK(word.get(Signal::ALU) == 15);
  CHECK(word.is_enabled(Signal::ALU));
  word.clear(Signal::ALU);
  CHECK(word == ControlWord{});
}
