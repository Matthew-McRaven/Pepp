/*
 * Copyright (c) 2026 J. Stanley Warford, Matthew McRaven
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
#include "./api.hpp"

namespace {
template <typename Register, typename CSR, typename Mnemonic>
void inner_add(PepISA3CPU::ISA isa, Register target_reg, Register other_reg, Mnemonic op) {
  auto [sys, mem, cpu] = make_cpu(isa);
  // Loop over a subset of possible values for the target register.
  u16 tmp;
  auto [init_reg] = GENERATE(table<u16>({0, 1, 0x7fff, 0x8000, 0x8FFF, 0xFFFF}));
  DYNAMIC_SECTION("with initial value " << init_reg) {
    for (u16 opspec = 0; static_cast<u32>(opspec) + 1 < 0x1'0000; opspec++) {
      u32 result = static_cast<u32>(opspec) + static_cast<u32>(init_reg);
      u16 endRegVal = result;

      // Object code for instruction under test.
      auto program =
          std::array<u8, 3>{(u8)op, static_cast<uint8_t>((opspec >> 8) & 0xff), static_cast<uint8_t>(opspec & 0xff)};

      cpu->registers()->clear(0);
      cpu->csrs()->clear(0);
      cpu->write_register(target_reg, init_reg);

      REQUIRE_NOTHROW(mem->write(0, {program.data(), program.size()}, rw));
      REQUIRE_NOTHROW(cpu->clock_tick(PulseIndex{0}, 0));

      CHECK(reg(cpu, Register::SP) == 0);
      CHECK(reg(cpu, other_reg) == 0);
      CHECK(reg(cpu, Register::PC) == 0x3);
      CHECK(reg(cpu, Register::IS) == (u8)op);
      // OS loaded the Mem[0x0001-0x0002].
      CHECK(reg(cpu, Register::OS) == opspec);
      // Check that target register had arithmetic performed.
      CHECK(reg(cpu, target_reg) == endRegVal);
      // Check that target status bits match RTL.
      CHECK(csr(cpu, CSR::N) == (endRegVal & 0x8000 ? 1 : 0));
      CHECK(!!csr(cpu, CSR::Z) == (endRegVal == 0));
      auto input_sign_match = ~(init_reg ^ opspec) & 0x8000;
      auto output_sign_match = ~(endRegVal ^ init_reg) & 0x8000;
      // Explicitly check that if input signs do no match, thatV is always
      // false.
      auto signed_overflow = input_sign_match ? input_sign_match != output_sign_match : false;
      CHECK(!!csr(cpu, CSR::V) == signed_overflow);
      bool set_c = result & 0x1'0000;
      CHECK(csr(cpu, CSR::C) == set_c);
    }
  }
}
template <typename Register, typename CSR, typename Mnemonic>
void inner_sub(PepISA3CPU::ISA isa, Register target_reg, Register other_reg, Mnemonic op) {
  auto [sys, mem, cpu] = make_cpu(isa);
  // Loop over a subset of possible values for the target register.
  u16 tmp;
  auto [init_reg] = GENERATE(table<u16>({0, 1, 0x7fff, 0x8000, 0x8FFF, 0xFFFF}));
  DYNAMIC_SECTION("with initial value " << init_reg) {
    for (u16 opspec = 0; static_cast<u32>(opspec) + 1 < 0x1'0000; opspec++) {
      u32 result = static_cast<u16>(~opspec) + static_cast<u32>(init_reg) + 1_u32;
      u16 endRegVal = result;

      // Object code for instruction under test.
      auto program = std::array<u8, 3>{(u8)op, static_cast<u8>((opspec >> 8) & 0xff), static_cast<u8>(opspec & 0xff)};

      cpu->registers()->clear(0);
      cpu->csrs()->clear(0);
      cpu->write_register(target_reg, init_reg);

      REQUIRE_NOTHROW(mem->write(0, {program.data(), program.size()}, rw));
      REQUIRE_NOTHROW(cpu->clock_tick(PulseIndex{0}, 0));

      CHECK(reg(cpu, Register::SP) == 0);
      CHECK(reg(cpu, other_reg) == 0);
      CHECK(reg(cpu, Register::PC) == 0x3);
      CHECK(reg(cpu, Register::IS) == (u8)op);
      // OS loaded the Mem[0x0001-0x0002].
      CHECK(reg(cpu, Register::OS) == opspec);
      // Check that target register had arithmetic performed.
      CHECK(reg(cpu, target_reg) == endRegVal);
      // Check that target status bits match RTL.
      CHECK(csr(cpu, CSR::N) == (endRegVal & 0x8000 ? 1 : 0));
      CHECK(!!csr(cpu, CSR::Z) == (endRegVal == 0));
      auto input_sign_match = ~(init_reg ^ (~opspec + 1)) & 0x8000;
      auto output_sign_match = ~(endRegVal ^ init_reg) & 0x8000;
      // Explicitly check that if input signs do no match, thatV is always
      // false.
      bool signed_overflow = input_sign_match ? input_sign_match != output_sign_match : false;
      CHECK(!!csr(cpu, CSR::V) == signed_overflow);
      // Pep/9 takes C from adding the operand's 16-bit negation.
      const u16 negated = ~opspec + 1;
      bool set_c = isa == PepISA3CPU::ISA::Pep9 ? endRegVal < init_reg || endRegVal < negated : bool(result & 0x1'0000);
      CHECK(csr(cpu, CSR::C) == set_c);
    }
  }
}
} // namespace

TEST_CASE("(new) Pep/10, ADDA, i", "[scope:core][scope:core.sim][kind:unit][arch:pep10]") {
  using Register = pep::Register;
  using CSR = pep::StatusBit;
  const Opcodes mn{pep::pep10::instructions};
  inner_add<Register, CSR, u8>(PepISA3CPU::ISA::Pep10, Register::A, Register::X, mn("ADDA"));
}
TEST_CASE("(new) Pep/10, ADDX, i", "[scope:core][scope:core.sim][kind:unit][arch:pep10]") {
  using Register = pep::Register;
  using CSR = pep::StatusBit;
  const Opcodes mn{pep::pep10::instructions};
  inner_add<Register, CSR, u8>(PepISA3CPU::ISA::Pep10, Register::X, Register::A, mn("ADDX"));
}
TEST_CASE("(new) Pep/9, ADDA, i", "[scope:core][scope:core.sim][kind:unit][arch:pep10]") {
  using Register = pep::Register;
  using CSR = pep::StatusBit;
  const Opcodes mn{pep::pep9::instructions};
  inner_add<Register, CSR, u8>(PepISA3CPU::ISA::Pep9, Register::A, Register::X, mn("ADDA"));
}
TEST_CASE("(new) Pep/9, ADDX, i", "[scope:core][scope:core.sim][kind:unit][arch:pep10]") {
  using Register = pep::Register;
  using CSR = pep::StatusBit;
  const Opcodes mn{pep::pep9::instructions};
  inner_add<Register, CSR, u8>(PepISA3CPU::ISA::Pep9, Register::X, Register::A, mn("ADDX"));
}

TEST_CASE("(new) Pep/10, SUBA, i", "[scope:core][scope:core.sim][kind:unit][arch:pep10]") {
  using Register = pep::Register;
  using CSR = pep::StatusBit;
  const Opcodes mn{pep::pep10::instructions};
  inner_sub<Register, CSR, u8>(PepISA3CPU::ISA::Pep10, Register::A, Register::X, mn("SUBA"));
}
TEST_CASE("(new) Pep/10, SUBX, i", "[scope:core][scope:core.sim][kind:unit][arch:pep10]") {
  using Register = pep::Register;
  using CSR = pep::StatusBit;
  const Opcodes mn{pep::pep10::instructions};
  inner_sub<Register, CSR, u8>(PepISA3CPU::ISA::Pep10, Register::X, Register::A, mn("SUBX"));
}
TEST_CASE("(new) Pep/9, SUBA, i", "[scope:core][scope:core.sim][kind:unit][arch:pep10]") {
  using Register = pep::Register;
  using CSR = pep::StatusBit;
  const Opcodes mn{pep::pep9::instructions};
  inner_sub<Register, CSR, u8>(PepISA3CPU::ISA::Pep9, Register::A, Register::X, mn("SUBA"));
}
TEST_CASE("(new) Pep/9, SUBX, i", "[scope:core][scope:core.sim][kind:unit][arch:pep10]") {
  using Register = pep::Register;
  using CSR = pep::StatusBit;
  const Opcodes mn{pep::pep9::instructions};
  inner_sub<Register, CSR, u8>(PepISA3CPU::ISA::Pep9, Register::X, Register::A, mn("SUBX"));
}
