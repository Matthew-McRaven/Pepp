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
#pragma once

#include <catch/catch.hpp>
#include <fmt/format.h>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include "core/arch/pepx/isa/pep10.hpp"
#include "core/driver/executable.hpp"
#include "core/formats/ar/packed_archive.hpp"
#include "core/formats/elf/packed_input_group.hpp"
#include "core/sim/loader.hpp"
#include "core/sim/system.hpp"
#include "core/sim/systemparser.hpp"

// Assembles the source and links it, with any other input, into a user program.
inline pepp::tc::ExecutableResult assemble_user(std::string source, std::optional<pepp::link::LinkInput> input) {
  pepp::tc::ExecutableSpec spec;
  spec.sources.push_back(pepp::tc::AssemblySource{"user.pep", pepp::tc::Pep10DriverOptions{}, {}, std::move(source)});
  spec.link.inputs.push_back({pepp::link::LinkInput::Script{pepp::link::pep_user_script()}});
  if (input) spec.link.inputs.push_back(std::move(*input));
  return pepp::tc::assemble_and_link(std::move(spec));
}

// Returns the assembler's and linker's messages, one per line.
inline std::string diagnostics_of(pepp::tc::ExecutableResult &program) {
  std::string messages;
  program.for_each_diagnostic(
      [&](const pepp::tc::SourceDiagnostic &d) { messages += fmt::format("{}: {}\n", d.line, d.message); });
  return messages;
}

struct RunResult {
  u16 a = 0, x = 0;
};

// Runs the main defined by the assembler text or by the other input, with no OS, and returns the values it leaves in A
// and X. Fails the test if the text does not assemble and link, or if main does not return or does not restore SP.
inline RunResult run_main(std::string_view text, std::optional<pepp::link::LinkInput> input = {}) {
  // The startup code halts with a byte store to pwrOff, since a word would run past the end of memory. Stores leave A
  // and X unchanged.
  const std::string source =
      fmt::format("CALL main\nSTBA {},d\n{}", static_cast<u16>(pep::pep10::MemoryVectors::PwrOff), text);
  INFO(source);
  auto program = assemble_user(source, std::move(input));
  INFO(diagnostics_of(program));
  REQUIRE(program.ok());

  const auto system = create_standard_pep10_system();
  system->initialize();
  const Device *cpu = system->find_absolute("/cpu");
  REQUIRE(cpu != nullptr);
  auto *scan = system->register_scan();
  const auto a = *scan->find("/cpu:A"), x = *scan->find("/cpu:X");
  const auto sp = *scan->find("/cpu:SP"), pc = *scan->find("/cpu:PC");

  // With no OS, the memory vectors hold nothing, so set PC and SP directly.
  constexpr u16 initial_sp = 0xF000;
  Loader loader(system.get());
  loader.add_group(pepp::bts::to_input_group(program.open()), cpu->id());
  REQUIRE(loader.set_register(pc, 0));
  REQUIRE(loader.set_register(sp, initial_sp));
  REQUIRE(loader.run());

  // Writing pwrOff disables the clock, which makes tick_while() return.
  constexpr u64 max_ticks = 1'000'000;
  u64 ticks = 0;
  system->tick_while([&](Device::ID, u64) { return ++ticks < max_ticks; });
  REQUIRE(ticks != max_ticks);
  CHECK(scan->read<u16>(sp) == initial_sp);
  return {scan->read<u16>(a), scan->read<u16>(x)};
}

inline RunResult run_main(std::string_view text, pepp::bts::PackedInputArchive library) {
  return run_main(text, pepp::link::LinkInput{std::move(library)});
}

// Fails the test if the object has errors.
inline RunResult run_main(std::string_view text, pepp::tc::DriverResult object) {
  REQUIRE(object.ok());
  return run_main(text, pepp::link::LinkInput{pepp::tc::asmb::to_input_elf(*object.elf())});
}
