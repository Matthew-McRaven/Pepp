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
#include <nlohmann/json.hpp>
#include <string>
#include <tuple>
#include <utility>
#include <vector>
#include "core/arch/pepx/uarch/pep10.hpp"
#include "core/arch/pepx/uarch/pep9.hpp"
#include "core/langs/ucode/pep_parser.hpp"
#include "core/sim/clocktree.hpp"
#include "core/sim/cores/cpu/pep/pep_unit_tests.hpp"
#include "core/sim/memory/io/state.hpp"
#include "core/sim/memory/ram/dense.hpp"
#include "core/sim/system.hpp"
#include "core/sim/systemparser.hpp"

namespace {
using pep::uarch::CycleStatus;
const Operation rw{Operation::Type::Standard, Operation::Kind::data};

auto make_system(PepMicroCPU::ISA isa, u8 data_bus_bytes) {
  auto sys = std::make_unique<System>(System::Configuration{{.basename = "/", .compatible = System::compatible}});
  auto *mem = sys->make_device<Dense>(
      Dense::Configuration{{.basename = "memory", .compatible = Dense::compatible}, 0x00, AddressSpan(0x0000, 0xFFFF)});
  auto *cpu = sys->make_device<PepMicroCPU>(
      PepMicroCPU::Configuration{
          {{.basename = "cpu", .compatible = PepMicroCPU::compatible}, isa, "/memory", "/clk"}, data_bus_bytes},
      sys.get());
  sys->make_device<StateRegister>(StateRegister::Configuration{
      {.basename = "pwrOff", .compatible = StateRegister::compatible}, 0, AddressSpan(0, 0)});
  using E = pepp::ClockEnable;
  sys->make_device<pepp::IdealClock>(
      pepp::IdealClock::Configuration{{.basename = "clk", .compatible = pepp::IdealClock::compatible},
                                      1000,
                                      E::Configuration{.source = "/pwrOff", .mode = E::DisableOnWrite{}}});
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

// Runs source until the CPU powers off, returning the final status. Must run once per system, since pwrOff stays set.
CycleStatus run(System &sys, PepMicroCPU &cpu, const std::string &source) {
  load(cpu, source);
  for (int guard = 0; std::get<0>(sys.tick()) != Device::ID{}; guard++) REQUIRE(guard < 1000);
  return cpu.status();
}

u8 read_byte(const Dense &bank, u8 offset) { return bank.read<u8, false>(offset, rw).second; }

using pep::uarch::NamedRegister;

u8 offset(NamedRegister reg) { return std::to_underlying(reg); }

u8 initial_byte(PepMicroCPU::ISA isa, u8 offset) {
  const auto value = pep::uarch::initial_value_for(isa, offset);
  REQUIRE(value);
  return *value;
}

u16 initial_word(PepMicroCPU::ISA isa, u8 offset) {
  return (initial_byte(isa, offset) << 8) | initial_byte(isa, offset + 1);
}
} // namespace

TEST_CASE("Pep microcode CPU runs ALU operations", "[scope:core][scope:core.sim][kind:unit][arch:pep9][arch:pep10]") {
  const auto isa = GENERATE(PepMicroCPU::ISA::Pep9, PepMicroCPU::ISA::Pep10);
  const u8 bytes = GENERATE(1, 2);
  auto [sys, mem, cpu] = make_system(isa, bytes);
  const u8 a = offset(NamedRegister::A), m1 = offset(NamedRegister::M1), m4 = offset(NamedRegister::M4);
  using pep::uarch::StatusPosition, pep::uarch::csr_mask;
  const u8 n_mask = csr_mask(StatusPosition::N), c_mask = csr_mask(StatusPosition::C);

  SECTION("Reset loads constant registers") {
    CHECK(read_byte(*cpu->registers(), m4) == initial_byte(isa, m4));
    CHECK(read_byte(*cpu->registers(), m4 + 1) == initial_byte(isa, m4 + 1));
  }
  SECTION("ALU addition sets status and the C register") {
    const auto source =
        std::format("A={}, B={}, AMux=1, ALU=1, CMux=1, C={}; NCk, LoadCk", m4, m1, a);
    CHECK(run(*sys, *cpu, source) == CycleStatus::Ok);
    CHECK(read_byte(*cpu->registers(), a) == (initial_byte(isa, m4) + initial_byte(isa, m1)));
    CHECK((read_byte(*cpu->csrs(), 0) & n_mask) == n_mask);
  }
  SECTION("LoadCk does not overwrite constant registers") {
    const auto source = std::format("A={}, AMux=1, ALU=0, CMux=1, C={}; LoadCk", a, m4);
    CHECK(run(*sys, *cpu, source) == CycleStatus::Ok);
    CHECK(read_byte(*cpu->registers(), m4) == initial_byte(isa, m4));
  }
  SECTION("CMux=0 puts the pre-edge NZVC on the C bus") {
    // NCk clears N on a zero result, so CMux=0 must sample the pre-edge status. S is outside the low nibble.
    load(*cpu, std::format("A={}, AMux=1, ALU=0, CMux=0, C={}; NCk, LoadCk", a, a + 1));
    const u8 status = n_mask | c_mask | csr_mask(StatusPosition::S);
    (void)cpu->csrs()->write(0, {&status, 1}, rw);
    cpu->clock_tick(PulseIndex{0}, 0);
    CHECK(read_byte(*cpu->registers(), a + 1) == (n_mask | c_mask));
    CHECK(read_byte(*cpu->csrs(), 0) == (status & ~n_mask));
    CHECK(cpu->status() == CycleStatus::Ok);
    CHECK(dynamic_cast<StateRegister *>(sys->find_absolute("/pwrOff"))->changed());
  }
}

TEST_CASE("Pep microcode CPU accesses memory", "[scope:core][scope:core.sim][kind:unit][arch:pep10]") {
  const auto isa = PepMicroCPU::ISA::Pep10;
  const u8 bytes = GENERATE(1, 2);
  auto [sys, mem, cpu] = make_system(isa, bytes);
  const u8 a = offset(NamedRegister::A), m5 = offset(NamedRegister::M5);
  const u16 address = initial_word(isa, m5);
  // A word bus aligns the address down to an even one.
  const bool wide = bytes == 2;
  const auto mar = std::format("A={}, B={}{}; MARCk\n", m5, m5 + 1, wide ? ", MARMux=1" : "");
  const u8 high = m5, low = m5 + 1_u8;

  SECTION("Read") {
    mem->write<u8>(address, 0x17, rw);
    mem->write<u8>(address - 1, 0x67, rw);
    const auto latch = wide ? "MemRead, MDROMux=0, MDREMux=0; MDROCk, MDRECk\n" : "MemRead, MDRMux=0; MDRCk\n";
    auto source = mar + "MemRead\nMemRead\n" + latch;
    if (wide)
      source += std::format("EOMux=0, AMux=0, ALU=0, CMux=1, C={}; LoadCk\n"
                            "EOMux=1, AMux=0, ALU=0, CMux=1, C={}; LoadCk",
                            a, a + 1);
    else source += std::format("AMux=0, ALU=0, CMux=1, C={}; LoadCk", a);
    CHECK(run(*sys, *cpu, source) == CycleStatus::Ok);
    if (wide) CHECK(read_byte(*cpu->registers(), a) == 0x67);
    CHECK(read_byte(*cpu->registers(), a + (wide ? 1 : 0)) == 0x17);
    // After the last line, MAR holds the address, no transaction is in progress, and the micro-PC is past the store.
    using pep::uarch::HiddenRegister;
    const auto &hidden = *cpu->hidden();
    CHECK(read_byte(hidden, std::to_underlying(HiddenRegister::MARA)) == (address >> 8));
    CHECK(read_byte(hidden, std::to_underlying(HiddenRegister::MARB)) == (address & 0xFF));
    CHECK(read_byte(hidden, std::to_underlying(HiddenRegister::MDRO)) == (wide ? 0x17 : 0));
    CHECK(read_byte(hidden, std::to_underlying(HiddenRegister::MemoryCycle)) == 0);
    CHECK(cpu->micro_pc() == cpu->control_section().control_store().size());
  }
  SECTION("Write") {
    std::string source = mar;
    if (wide)
      source += std::format("A={}, AMux=1, ALU=0, CMux=1, MDROMux=1; MDROCk\n"
                            "MemWrite, A={}, AMux=1, ALU=0, CMux=1, MDREMux=1; MDRECk\nMemWrite\nMemWrite",
                            low, high);
    else source += std::format("MemWrite, A={}, AMux=1, ALU=0, CMux=1, MDRMux=1; MDRCk\nMemWrite\nMemWrite", high);
    CHECK(run(*sys, *cpu, source) == CycleStatus::Ok);
    CHECK(mem->read<u8, false>(address, rw).second == (wide ? (address & 0xFF) : (address >> 8)));
    if (wide) CHECK(mem->read<u8, false>(address - 1, rw).second == (address >> 8));
  }
  SECTION("Write cut short by the end of the control store does not reach memory") {
    const auto mdr = wide ? "MDREMux=1; MDRECk" : "MDRMux=1; MDRCk";
    const auto source = mar + std::format("MemWrite, A={}, AMux=1, ALU=0, CMux=1, {}\nMemWrite\nA=5", high, mdr);
    CHECK(run(*sys, *cpu, source) == CycleStatus::Ok);
    CHECK(mem->read<u8, false>(address, rw).second == 0);
    CHECK(mem->read<u8, false>(address - 1, rw).second == 0);
  }
  SECTION("Changing MAR mid-read stops the CPU until reset") {
    CHECK(run(*sys, *cpu, mar + "MemRead; MARCk\nMemRead") == CycleStatus::ChangedAddress);
    cpu->reset();
    CHECK(cpu->status() == CycleStatus::Ok);
  }
  SECTION("Latching MDR before the read completes stops the CPU") {
    const char *early = wide ? "MemRead, MDREMux=0; MDRECk\nMemRead" : "MemRead, MDRMux=0; MDRCk\nMemRead";
    CHECK(run(*sys, *cpu, early) == CycleStatus::MemoryTooSoon);
  }
}

TEST_CASE("Pep microcode CPU exposes its banks to the debugger",
          "[scope:core][scope:core.sim][kind:unit][arch:pep10][!throws]") {
  const auto isa = PepMicroCPU::ISA::Pep10;
  const u8 bytes = GENERATE(1, 2);
  auto [sys, mem, cpu] = make_system(isa, bytes);
  const u8 a = offset(NamedRegister::A), m1 = offset(NamedRegister::M1), m4 = offset(NamedRegister::M4);
  auto *scan = sys->register_scan();
  const auto ref = [&](std::string_view name) {
    const auto found = scan->find(name);
    REQUIRE(found);
    return *found;
  };

  // A word bus latches MAR from the MDRs unless MARMux=1.
  const auto source = std::format("A={}, B={}{}; MARCk\nA={}, B={}, AMux=1, ALU=1, CMux=1, C={}; NCk, LoadCk",
                                  m4, m4 + 1, bytes == 2 ? ", MARMux=1" : "", m4, m1,
                                  a);
  CHECK(run(*sys, *cpu, source) == CycleStatus::Ok);
  CHECK(scan->read<u16>(ref("M4")) == initial_word(isa, m4));
  CHECK((scan->read<u16>(ref("A")) >> 8) == ((initial_byte(isa, m4) + initial_byte(isa, m1)) & 0xFF));
  CHECK(scan->read<u8>(ref("N")) == 1);
  CHECK(scan->read<u8>(ref("MARA")) == initial_byte(isa, m4));
  CHECK(scan->read<u8>(ref("MARB")) == initial_byte(isa, m4 + 1));
  CHECK(scan->read<u16>(ref("MicroPC")) == 2);
  CHECK(scan->read<u8>(ref("MemoryCycle")) == 0);
  CHECK_THROWS(scan->write<u16>(ref("M4"), 0));
}

TEST_CASE("Standard Pep microcode systems", "[scope:core][scope:core.sim][kind:int][arch:pep9][arch:pep10]") {
  const auto isa = GENERATE(PepMicroCPU::ISA::Pep9, PepMicroCPU::ISA::Pep10);
  const u8 bytes = GENERATE(1, 2);
  // A round trip through JSON checks the CPU's parser and serializer.
  nlohmann::json json;
  serialize_system(create_standard_pep_microcode_system(isa, bytes).get(), json);
  auto sys = parse_system(json.dump());
  sys->initialize();
  sys->reset();
  auto *cpu = dynamic_cast<PepMicroCPU *>(sys->find_absolute("/cpu"));
  REQUIRE(cpu);
  CHECK(cpu->casted_config().isa == isa);
  CHECK(cpu->casted_config().data_bus_bytes == bytes);
  CHECK(run(*sys, *cpu, "A=0") == CycleStatus::Ok);
}

TEST_CASE("Pep microcode unit tests", "[scope:core][scope:core.sim][kind:int][arch:pep10][!throws]") {
  auto [sys, mem, cpu] = make_system(PepMicroCPU::ISA::Pep10, 1);
  const u8 a = offset(NamedRegister::A), x = offset(NamedRegister::X);
  // Copies X to A. IR is 3 bytes wide, and M1 is read-only.
  const auto source = std::format("UnitPre: X=0x1234, IR=0x123456, Mem[0x0010]=0xABCD, S=1, M1=0x0002\n"
                                  "A={}, AMux=1, ALU=0, CMux=1, C={}; LoadCk\n"
                                  "A={}, AMux=1, ALU=0, CMux=1, C={}; LoadCk\n"
                                  "UnitPost: A=0x1234, IR=0x123456, Mem[0x0010]=0xABCD, S=1\n"
                                  "UnitPost: A=0x4321, M1=0x0001, S=0, Mem[0x0011]=0xAB\n",
                                  x, a, x + 1, a + 1);
  const auto program = pep::ucode::parse(source, cpu->description());
  REQUIRE(program.errors.empty());
  PepUnitTests tests(*sys, *cpu);
  tests.compile(program);
  cpu->set_control_store(pep::ucode::microcode(program));

  CHECK(tests.run_preconditions() == std::vector<ConditionFailure>{{.line = 0, .test = 4}});
  for (int guard = 0; std::get<0>(sys->tick()) != Device::ID{}; guard++) REQUIRE(guard < 1000);
  REQUIRE(cpu->status() == CycleStatus::Ok);
  CHECK(tests.run_postconditions() ==
        std::vector<ConditionFailure>{{.line = 4, .test = 0}, {.line = 4, .test = 2}, {.line = 4, .test = 3}});
}
