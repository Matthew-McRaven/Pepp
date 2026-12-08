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

TEST_CASE("(new) Pep/10, SCALL", "[scope:core][scope:core.sim][kind:instr][arch:pep10]") {
  using Register = pep::Register;
  const Opcodes mn{pep::pep10::instructions};
  auto [sys, mem, cpu] = make_cpu(PepISA3CPU::ISA::Pep10);
  const auto program = std::array<u8, 3>{(u8)mn("SCALL"), 0xCA, 0xBE};
  REQUIRE_NOTHROW(mem->write(0, {program.data(), program.size()}, rw));
  const auto os_sp = std::array<u8, 2>{0x80, 0x86};
  REQUIRE_NOTHROW(mem->write((u16)pep::pep10::MemoryVectors::SystemStackPtr, {os_sp.data(), os_sp.size()}, rw));

  cpu->registers()->clear(0);
  cpu->csrs()->clear(0);
  cpu->write_packed_csr(0b1101);
  cpu->write_register(Register::A, 0x1122);
  cpu->write_register(Register::X, 0xBAAD);
  cpu->write_register(Register::SP, 0xFEED);

  REQUIRE_NOTHROW(cpu->clock_tick(PulseIndex{0}, 0));

  const auto frame = std::array<u8, 12>{/*NZVC*/ 0b1101,
                                        /*A*/ 0x11,           0x22,
                                        /*X*/ 0xBA,           0xAD,
                                        /*PC*/ 0x00,          0x03,
                                        /*SP*/ 0xFE,          0xED,
                                        /*IS*/ (u8)mn("SCALL"),
                                        /*OS*/ 0xCA,          0xBE};
  const auto sp = reg(cpu, Register::SP);
  CHECK(sp + frame.size() == 0x8086);
  std::array<u8, 12> actual{};
  REQUIRE_NOTHROW(mem->read(sp, {actual.data(), actual.size()}, rw));
  for (std::size_t it = 0; it < frame.size(); ++it) CHECK(actual[it] == frame[it]);
}

TEST_CASE("(new) Pep/10, SRET", "[scope:core][scope:core.sim][kind:instr][arch:pep10]") {
  using Register = pep::Register;
  const Opcodes mn{pep::pep10::instructions};
  auto [sys, mem, cpu] = make_cpu(PepISA3CPU::ISA::Pep10);
  const auto program = std::array<u8, 1>{(u8)mn("SRET")};
  REQUIRE_NOTHROW(mem->write(0, {program.data(), program.size()}, rw));

  const auto frame = std::array<u8, 10>{/*NZVC*/ 0b1101,
                                        /*A*/ 0x11,          0x22,
                                        /*X*/ 0xBA,          0xAD,
                                        /*PC*/ 0xCA,         0xDE,
                                        /*SP*/ 0xFE,         0xED,
                                        /*IS*/ (u8)mn("SCALL")};
  const u16 frame_at = 0x8086 - 12;
  REQUIRE_NOTHROW(mem->write(frame_at, {frame.data(), frame.size()}, rw));

  cpu->registers()->clear(0);
  cpu->csrs()->clear(0);
  cpu->write_register(Register::SP, frame_at);

  REQUIRE_NOTHROW(cpu->clock_tick(PulseIndex{0}, 0));

  CHECK(cpu->read_packed_csr() == frame[0]);
  CHECK(reg(cpu, Register::A) == 0x1122);
  CHECK(reg(cpu, Register::X) == 0xBAAD);
  CHECK(reg(cpu, Register::PC) == 0xCADE);
  CHECK(reg(cpu, Register::SP) == 0xFEED);

  std::array<u8, 2> os_sp{};
  REQUIRE_NOTHROW(mem->read((u16)pep::pep10::MemoryVectors::SystemStackPtr, {os_sp.data(), os_sp.size()}, rw));
  CHECK((os_sp[0] << 8 | os_sp[1]) == 0x8086);
}

TEST_CASE("(new) Pep/9, traps and RETTR", "[scope:core][scope:core.sim][kind:unit][arch:pep9]") {
  using Register = pep::Register;
  const Opcodes mn{pep::pep9::instructions};
  auto [sys, mem, cpu] = make_cpu(PepISA3CPU::ISA::Pep9);
  // nonunary DECO then unary NOP0
  const auto program = std::array<u8, 4>{(u8)mn("DECO"), 0xCA, 0xBE, (u8)mn("NOP0")};
  REQUIRE_NOTHROW(mem->write(0, {program.data(), program.size()}, rw));
  const auto handler = std::array<u8, 1>{(u8)mn("RETTR")};
  REQUIRE_NOTHROW(mem->write(0x0100, {handler.data(), handler.size()}, rw));
  const auto os_sp = std::array<u8, 2>{0x80, 0x86}, trap_pc = std::array<u8, 2>{0x01, 0x00};
  REQUIRE_NOTHROW(mem->write(cpu->vectors().system_sp, {os_sp.data(), os_sp.size()}, rw));
  REQUIRE_NOTHROW(mem->write(cpu->vectors().trap_pc, {trap_pc.data(), trap_pc.size()}, rw));

  cpu->registers()->clear(0);
  cpu->csrs()->clear(0);
  cpu->write_packed_csr(0b1101);
  cpu->write_register(Register::A, 0x1122);
  cpu->write_register(Register::X, 0xBAAD);
  cpu->write_register(Register::SP, 0xFEED);

  REQUIRE_NOTHROW(cpu->clock_tick(PulseIndex{0}, 0));
  const auto frame = std::array<u8, 10>{/*NZVC*/ 0b1101,
                                        /*A*/ 0x11,          0x22,
                                        /*X*/ 0xBA,          0xAD,
                                        /*PC*/ 0x00,         0x03,
                                        /*SP*/ 0xFE,         0xED,
                                        /*IS*/ (u8)mn("DECO")};
  CHECK(reg(cpu, Register::SP) + frame.size() == 0x8086);
  CHECK(reg(cpu, Register::PC) == 0x0100);
  CHECK(reg(cpu, Register::OS) == 0xCABE);
  CHECK(reg(cpu, Register::X) == 0);
  std::array<u8, frame.size()> actual{};
  REQUIRE_NOTHROW(mem->read(reg(cpu, Register::SP), {actual.data(), actual.size()}, rw));
  CHECK(actual == frame);

  REQUIRE_NOTHROW(cpu->clock_tick(PulseIndex{0}, 0));
  CHECK(cpu->read_packed_csr() == 0b1101);
  CHECK(reg(cpu, Register::A) == 0x1122);
  CHECK(reg(cpu, Register::X) == 0xBAAD);
  CHECK(reg(cpu, Register::PC) == 0x0003);
  CHECK(reg(cpu, Register::SP) == 0xFEED);
  std::array<u8, 2> restored_sp{};
  REQUIRE_NOTHROW(mem->read(cpu->vectors().system_sp, {restored_sp.data(), restored_sp.size()}, rw));
  CHECK(restored_sp == os_sp);

  // A unary trap pushes the PC following its instruction specifier.
  REQUIRE_NOTHROW(cpu->clock_tick(PulseIndex{0}, 0));
  REQUIRE_NOTHROW(mem->read(reg(cpu, Register::SP), {actual.data(), actual.size()}, rw));
  CHECK(actual[6] == 0x04);
  CHECK(actual[9] == (u8)mn("NOP0"));
}
