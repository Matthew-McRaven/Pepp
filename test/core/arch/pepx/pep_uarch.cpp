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
#include <string>
#include "core/arch/pep/uarch/pep.hpp"
#include "core/arch/pepx/uarch/pep10.hpp"
#include "core/arch/pepx/uarch/pep9.hpp"

namespace {
// Check a datapath's signals against an old uarch class (e.g., Pep9ByteBus).
template <typename Old> void check_signals(const pep::uarch::Description &desc) {
  CHECK(desc.controls.size() == Old::signal_to_string().size());
  for (const auto &row : desc.controls) {
    INFO(std::string{row.name});
    const auto old = Old::parse_signal(row.name);
    REQUIRE(old.has_value());
    CHECK(Old::signal_to_string().at(*old) == row.name);
    CHECK(Old::signal_bit_size(*old) == row.bit_width);
    CHECK(Old::is_clock(*old) == (row.kind != pep::uarch::SignalKind::Value));
    CHECK((Old::signal_group(*old) == 1) == (row.kind == pep::uarch::SignalKind::Clock));
  }
}

// Check a datapath's MAR and MDR registers against an old uarch class.
template <typename Old> void check_hidden(const pep::uarch::Description &desc) {
  CHECK(desc.hidden.size() == Old::hidden_register_count());
  for (const auto &row : desc.hidden) {
    INFO(std::string{row.name});
    CHECK(static_cast<u8>(Old::string_to_hiddenregister().at(std::string{row.name})) == row.offset);
  }
}
} // namespace

// The old definitions declare only Pep/9's datapaths, and Pep/10 reused them.
TEST_CASE("Pep microarchitecture descriptions match old definitions",
          "[scope:core][scope:core.arch][kind:unit][arch:pep9][arch:pep10]") {
  using OldRegs = pepp::tc::arch::Pep9Registers;
  check_signals<pepp::tc::arch::Pep9ByteBus>(pep::pep9::one_byte_datapath);
  check_signals<pepp::tc::arch::Pep9WordBus>(pep::pep9::two_byte_datapath);
  check_hidden<pepp::tc::arch::Pep9ByteBus>(pep::pep9::one_byte_datapath);
  check_hidden<pepp::tc::arch::Pep9WordBus>(pep::pep9::two_byte_datapath);

  for (const auto &row : pep::pep9::bank_registers) {
    INFO(std::string{row.name});
    const auto old = OldRegs::parse_register(row.name);
    REQUIRE(old.has_value());
    CHECK(static_cast<u8>(*old) == row.offset);
    CHECK(OldRegs::register_byte_size(*old) == row.byte_width);
  }
  const auto &bits = pep::pep9::one_byte_datapath.status_bits;
  REQUIRE(bits.size() == OldRegs::csr_count());
  for (u8 index = 0; index < bits.size(); index++)
    CHECK(OldRegs::csr_name(static_cast<OldRegs::CSRs>(index)) == bits[index]);

  // Pep/10 changes a single constant.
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
