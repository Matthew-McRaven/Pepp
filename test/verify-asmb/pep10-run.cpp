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
#include <elfio/elfio.hpp>
#include <map>
#include <sstream>
#include <string>
#include <variant>
#include "core/driver/figure_build.hpp"
#include "core/driver/sim3_image.hpp"
#include "core/formats/elf/packed_access_symbol.hpp"
#include "core/formats/elf/packed_input_group.hpp"
#include "core/formats/elf/packed_ops.hpp"
#include "core/resources/figures/book.hpp"
#include "core/resources/figures/builtin_registry.hpp"
#include "core/resources/figures/figure.hpp"
#include "core/resources/figures/fragment.hpp"
#include "core/resources/tar_filesystem_provider.hpp"
#include "core/sim/api/loadable.hpp"
#include "core/sim/cores/cpu/pep/pep_isa.hpp"
#include "core/sim/devicetree.hpp"
#include "core/sim/loader.hpp"
#include "core/sim/memory/io/fifo.hpp"
#include "core/sim/system.hpp"
#include "core/sim/systemparser.hpp"
#include "sim3/subsystems/ram/broadcast/mmi.hpp"
#include "sim3/subsystems/ram/broadcast/mmo.hpp"
#include "sim3/systems/traced_pep_isa3_system.hpp"

namespace {
constexpr u64 max_ticks = 200'000;

std::string strip_cr(std::string text) {
  std::erase(text, '\r');
  return text;
}

// Relink os and user into the combined image read by sim3's loader, as term run does with a .pepo.
ELFIO::elfio sim3_elf(const pepp::tc::LinkedOS &os, const pepp::Figure &os_figure, pepp::tc::ExecutableResult &user) {
  auto relink = pepp::tc::parse_os_script(os_figure, "relink");
  REQUIRE(relink);
  auto *object = user.assemblies[0].elf();
  REQUIRE(object != nullptr);
  const auto image =
      pepp::tc::sim3_image(os.executable->open(), pepp::tc::asmb::to_input_elf(*object), std::move(*relink));
  INFO(image.error_or(""));
  REQUIRE(image);
  ELFIO::elfio elf;
  std::istringstream stream(std::string(image->begin(), image->end()), std::ios::binary);
  REQUIRE(elf.load(stream));
  return elf;
}

// Run elf on sim3 until it writes pwrOff, and return everything written to charOut.
std::string run_sim3(const ELFIO::elfio &elf, const std::string &input) {
  auto system = targets::isa::systemFromElf(elf, true);
  REQUIRE(!system.isNull());
  system->init();
  if (auto charIn = system->input("charIn"); charIn)
    for (auto c : input) charIn->endpoint()->append_value(c);
  auto pwrOff = system->output("pwrOff")->endpoint();
  while (system->currentTick() < max_ticks && !pwrOff->next_value().has_value())
    system->tick(sim::api2::Scheduler::Mode::Jump);
  CHECK(system->currentTick() != max_ticks);
  std::string output;
  if (auto charOut = system->output("charOut"); charOut) {
    auto endpoint = charOut->endpoint();
    endpoint->set_to_head();
    for (auto next = endpoint->next_value(); next.has_value(); next = endpoint->next_value()) output.push_back(*next);
  }
  return output;
}

FIFORegister *find_fifo(System &system, std::string_view name) {
  const auto matches = system.find_all(name);
  REQUIRE(matches.size() == 1);
  auto *fifo = dynamic_cast<FIFORegister *>(matches.front());
  REQUIRE(fifo != nullptr);
  return fifo;
}

// Return the value of .BURN, which is needed to locate Pep/9's memory vectors.
u16 burn_address(const pepp::tc::ExecutableResult &os) {
  using namespace pepp::bts;
  const auto elf = os.open();
  const auto &file = *std::get<std::unique_ptr<PackedInputElfBE32>>(elf);
  const PackedSymbolReader<ElfBits::b32, ElfEndian::be> symtab(file, find_named_section(file, ".symtab"));
  const auto index = symtab.find_symbol(".BURN");
  REQUIRE(index != 0);
  return static_cast<u16>(u32{symtab.get_symbol(index).st_value});
}

// Load os and user into a fresh core system and run it until it writes pwrOff. Returns everything written to charOut.
std::string run_core(std::unique_ptr<System> system, const pepp::tc::ExecutableResult &os,
                     const pepp::tc::ExecutableResult &user, const std::string &input) {
  REQUIRE(system != nullptr);
  system->initialize();

  Loadable *cpu = nullptr;
  Device::ID cpu_id{};
  for (auto *dev : *system->root())
    if (auto *loadable = dev->capability<Loadable>()) cpu = loadable, cpu_id = dev->id();
  REQUIRE(cpu != nullptr);
  Loader loader(system.get());
  loader.add_group(pepp::bts::to_input_group(os.open()), cpu_id);
  loader.add_group(pepp::bts::to_input_group(user.open()), cpu_id);
  // Core init reads the memory vectors, so it must follow the program load.
  cpu->register_core_init(loader);
  REQUIRE(loader.run());

  for (const auto c : input) find_fifo(*system, "charIn")->input().push(static_cast<u8>(c));
  // Writing pwrOff disables every clock, which leaves tick() nothing to tick.
  u64 ticks = 0;
  while (ticks < max_ticks && std::get<0>(system->tick()) != Device::ID{}) ++ticks;
  CHECK(ticks != max_ticks);

  auto &out = find_fifo(*system, "charOut")->output();
  std::string output;
  for (auto it = out.begin(); it != out.end(); ++it) output.push_back(char(*it));
  return output;
}
} // namespace

TEST_CASE("Pep/10 figures on both simulators", "[scope:asm][kind:e2e][arch:pep10]") {
  pepp::BuiltinRegistry books(pepp::TarFilesystemProvider::embedded());
  const auto book = books.find_book("Computer Systems, 6th Edition");
  REQUIRE(book != nullptr);
  // Catch re-enters the test case for each section, so the cache must be static. Keyed by the manifest's default OS
  // figure name.
  static std::map<std::string, pepp::tc::LinkedOS> oses;

  for (const auto &figure : book->figures()) {
    if (figure->is_os() || figure->arch() != pepp::Architecture::PEP10 || !figure->has_fragment("pep")) continue;
    DYNAMIC_SECTION(figure->name_full()) {
      const auto *default_os = figure->default_os();
      REQUIRE(default_os != nullptr);
      auto &os = oses[default_os->name_full()];
      if (os.executable == nullptr) {
        os = pepp::tc::link_pep_os(*default_os, *book);
        REQUIRE(os.executable != nullptr);
        REQUIRE(os.executable->ok());
      }
      auto user = pepp::tc::link_pep_user(figure->name_full(), figure->find_fragment("pep")->contents(), os);
      REQUIRE(user.ok());
      const auto elf = sim3_elf(os, *default_os, user);

      int num = 0;
      for (const auto *io : figure->tests()) {
        INFO("IO " << num++ << " on: " << io->input);
        const auto input = strip_cr(io->input), output = strip_cr(io->output);
        CHECK(run_sim3(elf, input) == output);
        CHECK(run_core(create_standard_pep10_system(), *os.executable, user, input) == output);
      }
    }
  }
}

TEST_CASE("Pep/9 figures on both simulators", "[scope:asm][kind:e2e][arch:pep9]") {
  pepp::BuiltinRegistry books(pepp::TarFilesystemProvider::embedded());
  const auto book = books.find_book("Computer Systems, 5th Edition");
  REQUIRE(book != nullptr);
  const auto os_figure = book->find_figure("os", "pep9os");
  REQUIRE(os_figure != nullptr);
  // Catch re-enters the test case for each section, so link the OS once.
  static const auto os = pepp::tc::link_pep_os(*os_figure, *book);
  REQUIRE(os.executable != nullptr);
  REQUIRE(os.executable->ok());
  const auto burn = burn_address(*os.executable);

  for (const auto &figure : book->figures()) {
    if (figure->is_os() || !figure->has_fragment("pep") || !figure->default_os()) continue;
    DYNAMIC_SECTION(figure->name_full()) {
      auto user = pepp::tc::link_pep_user(figure->name_full(), figure->find_fragment("pep")->contents(), os);
      REQUIRE(user.ok());
      const auto elf = sim3_elf(os, *os_figure, user);
      int num = 0;
      for (const auto *io : figure->tests()) {
        INFO("IO " << num++ << " on: " << io->input);
        const auto input = strip_cr(io->input), output = strip_cr(io->output);
        CHECK(run_sim3(elf, input) == output);
        auto system = create_standard_pep9_system();
        auto *cpu = dynamic_cast<PepISA3CPU *>(system->find_absolute("/cpu"));
        REQUIRE(cpu != nullptr);
        cpu->set_burn(burn);
        CHECK(run_core(std::move(system), *os.executable, user, input) == output);
      }
    }
  }
}
