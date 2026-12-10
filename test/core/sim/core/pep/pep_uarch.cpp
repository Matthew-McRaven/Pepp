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
#include "core/sim/cores/cpu/pep/pep_uarch.hpp"
#include <catch.hpp>
#include <format>
#include <memory>
#include <string>
#include <tuple>
#include <utility>
#include "core/arch/pepx/uarch/pep10.hpp"
#include "core/arch/pepx/uarch/pep9.hpp"
#include "core/langs/ucode/pep_parser.hpp"
#include "core/sim/clocktree.hpp"
#include "core/sim/memory/ram/dense.hpp"
#include "core/sim/system.hpp"

namespace {
using pep::uarch::CycleStatus;
const Operation rw{Operation::Type::Standard, Operation::Kind::data};

auto make_system(PepMicroCPU::ISA isa, u8 data_bus_bytes) {
  auto sys = std::make_unique<System>(System::Configuration{{.basename = "/", .compatible = System::compatible}});
  auto *mem = sys->make_device<Dense>(
      Dense::Configuration{{.basename = "memory", .compatible = Dense::compatible}, 0x00, AddressSpan(0x0000, 0xFFFF)});
  auto *cpu = sys->make_device<PepMicroCPU>(
      PepMicroCPU::Configuration{{.basename = "cpu", .compatible = PepMicroCPU::compatible}, isa, data_bus_bytes,
                                 "/memory", "/clk"},
      sys.get());
  sys->make_device<pepp::IdealClock>(
      pepp::IdealClock::Configuration{{.basename = "clk", .compatible = pepp::IdealClock::compatible}, 1000});
  sys->initialize();
  cpu->reset();
  return std::make_tuple(std::move(sys), mem, cpu);
}

// Loads source into a freshly reset CPU.
void load(PepMicroCPU &cpu, const std::string &source) {
  auto program = pep::ucode::parse(source, cpu.description());
  REQUIRE(program.errors.empty());
  cpu.reset();
  cpu.set_control_store(pep::ucode::microcode(program));
}

// Runs source until the CPU stops, returning the final status.
CycleStatus run(PepMicroCPU &cpu, const std::string &source) {
  load(cpu, source);
  for (int guard = 0; cpu.status() == CycleStatus::Ok && guard < 1000; guard++) cpu.clock_tick(PulseIndex{0}, 0);
  return cpu.status();
}

u8 read_byte(const Dense &bank, u8 offset) { return bank.read<u8, false>(offset, rw).second; }


const pep::uarch::BankRegister &find(PepMicroCPU::ISA isa, std::string_view name) {
  const auto &bank = isa == PepMicroCPU::ISA::Pep9 ? pep::pep9::bank_registers : pep::pep10::bank_registers;
  const auto *reg = pep::uarch::find_register(bank, name);
  REQUIRE(reg);
  return *reg;
}
} // namespace

TEST_CASE("Pep microcode CPU runs ALU operations", "[scope:core][scope:core.sim][kind:unit][arch:pep9][arch:pep10]") {
  const auto isa = GENERATE(PepMicroCPU::ISA::Pep9, PepMicroCPU::ISA::Pep10);
  const u8 bytes = GENERATE(1, 2);
  auto [sys, mem, cpu] = make_system(isa, bytes);
  const auto &a = find(isa, "A"), &m1 = find(isa, "M1"), &m4 = find(isa, "M4");
  using pep::uarch::StatusPosition, pep::uarch::csr_mask;
  const u8 n_mask = csr_mask(StatusPosition::N), c_mask = csr_mask(StatusPosition::C);

  SECTION("Reset loads constant registers") {
    CHECK(read_byte(*cpu->registers(), m4.offset) == (*m4.constant >> 8));
    CHECK(read_byte(*cpu->registers(), m4.offset + 1) == (*m4.constant & 0xFF));
  }
  SECTION("ALU addition sets status and the C register") {
    const auto source =
        std::format("A={}, B={}, AMux=1, ALU=1, CMux=1, C={}; NCk, LoadCk", m4.offset, m1.offset, a.offset);
    CHECK(run(*cpu, source) == CycleStatus::Halted);
    CHECK(read_byte(*cpu->registers(), a.offset) == ((*m4.constant >> 8) + (*m1.constant >> 8)));
    CHECK((read_byte(*cpu->csrs(), 0) & n_mask) == n_mask);
  }
  SECTION("LoadCk does not overwrite constant registers") {
    const auto source = std::format("A={}, AMux=1, ALU=0, CMux=1, C={}; LoadCk", a.offset, m4.offset);
    CHECK(run(*cpu, source) == CycleStatus::Halted);
    CHECK(read_byte(*cpu->registers(), m4.offset) == (*m4.constant >> 8));
  }
  SECTION("CMux=0 puts the pre-edge NZVC on the C bus") {
    // NCk clears N on a zero result, so CMux=0 must sample the pre-edge status. S is outside the low nibble.
    load(*cpu, std::format("A={}, AMux=1, ALU=0, CMux=0, C={}; NCk, LoadCk", a.offset, a.offset + 1));
    const u8 status = n_mask | c_mask | csr_mask(StatusPosition::S);
    (void)cpu->csrs()->write(0, {&status, 1}, rw);
    cpu->clock_tick(PulseIndex{0}, 0);
    CHECK(read_byte(*cpu->registers(), a.offset + 1) == (n_mask | c_mask));
    CHECK(read_byte(*cpu->csrs(), 0) == (status & ~n_mask));
    CHECK(cpu->status() == CycleStatus::Halted);
  }
}

TEST_CASE("Pep microcode CPU accesses memory", "[scope:core][scope:core.sim][kind:unit][arch:pep10]") {
  const auto isa = PepMicroCPU::ISA::Pep10;
  const u8 bytes = GENERATE(1, 2);
  auto [sys, mem, cpu] = make_system(isa, bytes);
  const auto &a = find(isa, "A"), &m5 = find(isa, "M5");
  const u16 address = *m5.constant;
  // A word bus aligns the address down to an even one.
  const bool wide = bytes == 2;
  const auto mar = std::format("A={}, B={}{}; MARCk\n", m5.offset, m5.offset + 1, wide ? ", MARMux=1" : "");
  const u8 high = m5.offset, low = m5.offset + 1_u8;

  SECTION("Read") {
    mem->write<u8>(address, 0x17, rw);
    mem->write<u8>(address - 1, 0x67, rw);
    const auto latch = wide ? "MemRead, MDROMux=0, MDREMux=0; MDROCk, MDRECk\n" : "MemRead, MDRMux=0; MDRCk\n";
    auto source = mar + "MemRead\nMemRead\n" + latch;
    if (wide)
      source += std::format("EOMux=0, AMux=0, ALU=0, CMux=1, C={}; LoadCk\n"
                            "EOMux=1, AMux=0, ALU=0, CMux=1, C={}; LoadCk",
                            a.offset, a.offset + 1);
    else source += std::format("AMux=0, ALU=0, CMux=1, C={}; LoadCk", a.offset);
    CHECK(run(*cpu, source) == CycleStatus::Halted);
    if (wide) CHECK(read_byte(*cpu->registers(), a.offset) == 0x67);
    CHECK(read_byte(*cpu->registers(), a.offset + (wide ? 1 : 0)) == 0x17);
    // After the last line, MAR holds the address, no transaction is in progress, and the micro-PC is past the store.
    using pep::uarch::Hidden;
    const auto &hidden = *cpu->hidden();
    CHECK(read_byte(hidden, std::to_underlying(Hidden::MARA)) == (address >> 8));
    CHECK(read_byte(hidden, std::to_underlying(Hidden::MARB)) == (address & 0xFF));
    CHECK(read_byte(hidden, std::to_underlying(Hidden::MDRO)) == (wide ? 0x17 : 0));
    CHECK(read_byte(hidden, std::to_underlying(Hidden::MemoryCycle)) == 0);
    CHECK(cpu->micro_pc() == cpu->control_section().control_store().size());
  }
  SECTION("Write") {
    std::string source = mar;
    if (wide)
      source += std::format("A={}, AMux=1, ALU=0, CMux=1, MDROMux=1; MDROCk\n"
                            "MemWrite, A={}, AMux=1, ALU=0, CMux=1, MDREMux=1; MDRECk\nMemWrite\nMemWrite",
                            low, high);
    else source += std::format("MemWrite, A={}, AMux=1, ALU=0, CMux=1, MDRMux=1; MDRCk\nMemWrite\nMemWrite", high);
    CHECK(run(*cpu, source) == CycleStatus::Halted);
    CHECK(mem->read<u8, false>(address, rw).second == (wide ? (address & 0xFF) : (address >> 8)));
    if (wide) CHECK(mem->read<u8, false>(address - 1, rw).second == (address >> 8));
  }
  SECTION("Write cut short by the end of the control store does not reach memory") {
    const auto mdr = wide ? "MDREMux=1; MDRECk" : "MDRMux=1; MDRCk";
    const auto source = mar + std::format("MemWrite, A={}, AMux=1, ALU=0, CMux=1, {}\nMemWrite\nA=5", high, mdr);
    CHECK(run(*cpu, source) == CycleStatus::Halted);
    CHECK(mem->read<u8, false>(address, rw).second == 0);
    CHECK(mem->read<u8, false>(address - 1, rw).second == 0);
  }
  SECTION("Errors stop the CPU") {
    CHECK(run(*cpu, mar + "MemRead; MARCk\nMemRead") == CycleStatus::ChangedAddress);
    const char *early = wide ? "MemRead, MDREMux=0; MDRECk\nMemRead" : "MemRead, MDRMux=0; MDRCk\nMemRead";
    CHECK(run(*cpu, early) == CycleStatus::MemoryTooSoon);
  }
}

TEST_CASE("Pep microcode CPU exposes its banks to the debugger",
          "[scope:core][scope:core.sim][kind:unit][arch:pep10][!throws]") {
  const auto isa = PepMicroCPU::ISA::Pep10;
  const u8 bytes = GENERATE(1, 2);
  auto [sys, mem, cpu] = make_system(isa, bytes);
  const auto &a = find(isa, "A"), &m1 = find(isa, "M1"), &m4 = find(isa, "M4");
  auto *scan = sys->register_scan();
  const auto ref = [&](std::string_view name) {
    const auto found = scan->find(name);
    REQUIRE(found);
    return *found;
  };

  // A word bus latches MAR from the MDRs unless MARMux=1.
  const auto source = std::format("A={}, B={}{}; MARCk\nA={}, B={}, AMux=1, ALU=1, CMux=1, C={}; NCk, LoadCk",
                                  m4.offset, m4.offset + 1, bytes == 2 ? ", MARMux=1" : "", m4.offset, m1.offset,
                                  a.offset);
  CHECK(run(*cpu, source) == CycleStatus::Halted);
  CHECK(scan->read<u16>(ref("M4")) == *m4.constant);
  CHECK((scan->read<u16>(ref("A")) >> 8) == (((*m4.constant >> 8) + (*m1.constant >> 8)) & 0xFF));
  CHECK(scan->read<u8>(ref("N")) == 1);
  CHECK(scan->read<u8>(ref("MARA")) == (*m4.constant >> 8));
  CHECK(scan->read<u8>(ref("MARB")) == (*m4.constant & 0xFF));
  CHECK(scan->read<u16>(ref("MicroPC")) == 2);
  CHECK(scan->read<u8>(ref("MemoryCycle")) == 0);
  CHECK_THROWS(scan->write<u16>(ref("M4"), 0));
}
