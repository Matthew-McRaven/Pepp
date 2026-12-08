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
#include <algorithm>
#include <catch.hpp>
#include <memory>
#include <tuple>
#include "core/arch/pepx/isa/pep9.hpp"
#include "core/sim/clocktree.hpp"
#include "core/sim/cores/cpu/pep/pep_isa.hpp"
#include "core/sim/memory/io/state.hpp"
#include "core/sim/memory/ram/dense.hpp"
#include "core/sim/system.hpp"

namespace {
// Build a Pep/9 system with pwrOff at top level (shared) or under the CPU.
auto make_system(bool shared) {
  auto sys = std::make_unique<System>(System::Configuration{{.basename = "/", .compatible = System::compatible}});

  auto *mem = sys->make_device<Dense>(
      Dense::Configuration{{.basename = "memory", .compatible = Dense::compatible}, 0x00, AddressSpan(0x0000, 0xFFFF)});

  if (shared)
    sys->make_device<StateRegister>(StateRegister::Configuration{
        {.basename = "pwrOff", .compatible = StateRegister::compatible}, 0, AddressSpan(0, 0)});

  auto *cpu = sys->make_device<PepISA3CPU>(
      PepISA3CPU::Configuration{
          {.basename = "cpu", .compatible = PepISA3CPU::compatible}, PepISA3CPU::ISA::Pep9, "/memory", "/clk"},
      sys.get());

  sys->make_device<pepp::IdealClock>(
      pepp::IdealClock::Configuration{{.basename = "clk", .compatible = pepp::IdealClock::compatible}, 1000});

  sys->initialize();
  return std::make_tuple(std::move(sys), mem, cpu);
}
} // namespace

TEST_CASE("Pep/9 executing STOP affects pwrOff", "[scope:core][scope:core.sim][kind:unit][arch:pep9]") {
  const auto stop = std::ranges::find(pep::pep9::instructions, "STOP", &pep::InstructionDefinition::mnemonic);
  REQUIRE(stop != pep::pep9::instructions.end());
  for (const bool shared : {false, true}) {
    INFO("shared pwrOff: " << shared);
    auto [sys, mem, cpu] = make_system(shared);
    const auto pwroff = sys->find_all("pwrOff");
    REQUIRE(pwroff.size() == 1);
    CHECK(cpu->pwroff() == pwroff.front()->capability<Target>());

    mem->write<u8>(0, stop->base, Operation{Operation::Type::Standard, Operation::Kind::data});
    cpu->clock_tick(PulseIndex{0}, 0);
    CHECK(dynamic_cast<StateRegister *>(pwroff.front())->changed());
  }
}
