/*
 * Copyright (c) 2023-2024 J. Stanley Warford, Matthew McRaven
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

#include <QtCore>
#include <catch.hpp>
#include <optional>
#include <ranges>
#include <string>
#include <vector>
#include "core/langs/ucode/pep_parser.hpp"
#include "core/langs/ucode/pep_str.hpp"
#include "core/resources/figures/book.hpp"
#include "core/resources/figures/builtin_registry.hpp"
#include "core/resources/figures/figure.hpp"
#include "core/resources/figures/fragment.hpp"
#include "core/resources/figures/tar_filesystem_provider.hpp"
#include "core/sim/cores/cpu/pep/pep_uarch.hpp"
#include "core/sim/cores/cpu/pep/pep_unit_tests.hpp"
#include "core/sim/system.hpp"
#include "core/sim/systemparser.hpp"
#include "fmt/ranges.h"

namespace {
const auto lf = QRegularExpression("\r");

// Joins the error messages of a program with commas.
std::string join_errors(const pep::ucode::Program &program) {
  std::vector<std::string> errors;
  for (const auto &[line, error] : program.errors) errors.push_back(fmt::format("{}: {}", line, error));
  return fmt::format("{}", fmt::join(errors, ", "));
}

std::optional<pep::ISA> isa_of(pepp::Architecture arch) {
  switch (arch) {
  case pepp::Architecture::PEP9: return pep::ISA::Pep9;
  case pepp::Architecture::PEP10: return pep::ISA::Pep10;
  default: return std::nullopt;
  }
}

// Runs each of figure's tests on a fresh system, so that memory, registers, and pwrOff start from reset.
void execute(pep::ISA isa, u8 data_bus_bytes, const std::string &name, const pep::ucode::Program &assembled_figure,
             const pepp::Figure &figure) {
  const auto microcode = pep::ucode::microcode(assembled_figure);
  REQUIRE(microcode.size() > 0);
  for (const auto &io : figure.tests()) {
    const auto input = QString::fromStdString(io->input).replace(lf, "").toStdString();
    DYNAMIC_SECTION(name << " on: " << input) {
      auto sys = create_standard_pep_microcode_system(isa, data_bus_bytes);
      sys->initialize();
      sys->reset();
      auto *cpu = dynamic_cast<PepMicroCPU *>(sys->find_absolute("/cpu"));
      REQUIRE(cpu != nullptr);
      const auto &datapath = cpu->description();
      const auto assembled_test = pep::ucode::parse(input, datapath);
      if (!assembled_test.errors.empty()) FAIL("Errors in tests assembly: " + join_errors(assembled_test));
      cpu->set_control_store(microcode);
      PepUnitTests tests(*sys, *cpu);
      tests.compile(assembled_test);

      CHECK(tests.run_preconditions().empty());
      for (int guard = 0; std::get<0>(sys->tick()) != Device::ID{}; guard++) REQUIRE(guard < 100'000);
      CHECK(cpu->status() == pep::uarch::CycleStatus::Ok);
      const auto failures = tests.run_postconditions();
      if (!failures.empty()) {
        std::vector<std::string> failed;
        for (const auto &failure : failures)
          failed.emplace_back(pep::ucode::format(assembled_test.lines[failure.line].tests[failure.test], datapath));
        FAIL("Unit tests failed: " + fmt::format("{}", fmt::join(failed, ", ")));
      }
    }
  }
}

} // namespace

TEST_CASE("Pep/9 Microcode Assembly & Simulation", "[scope:mc2][kind:e2e][arch:pep10][arch:pep9][tc2]") {
  using namespace Qt::StringLiterals;
  auto fs = pepp::TarFilesystemProvider::embedded();
  auto bookReg = pepp::BuiltinRegistry(std::move(fs));
  auto book5 = bookReg.find_book(pepp::edition_name(5));
  auto book6 = bookReg.find_book(pepp::edition_name(6));
  REQUIRE(book5 != nullptr);
  REQUIRE(book6 != nullptr);
  auto figures5 = book5->figures(), figures6 = book6->figures();
  auto probs5 = book5->problems(), probs6 = book6->problems();
  std::vector<std::vector<std::shared_ptr<pepp::Figure>>> _combined = {figures5, probs5, figures6, probs6};
  auto combined = std::views::join(_combined);
  for (auto &figure : combined) {
    const auto &frags = figure->named_fragments();
    if (!figure->has_fragment("pepcpu")) continue;
    auto name = u"Figure %1.%2"_s.arg(figure->name_chapter()).arg(figure->name_figure());
    auto nameAsStd = name.toStdString();
    int ed = figure->arch() == pepp::Architecture::PEP9 ? 5 : 6;
    DYNAMIC_SECTION("Microassemble CS" << ed << "E: " << nameAsStd) {
      auto source = frags.at("pepcpu");
      CHECK(figure->tests().size() > 0);
      REQUIRE(source != nullptr);
      const auto isa = isa_of(figure->arch());
      if (!isa) FAIL("Unsupported microcode architecture: " << pepp::arch_as_string(figure->arch()));
      u8 data_bus_bytes = 0;
      if (source->language == "pepcpu1") data_bus_bytes = 1;
      else if (source->language == "pepcpu2") data_bus_bytes = 2;
      else FAIL("Unrecognized microcode format: " << source->language);
      const auto &datapath = *pep::uarch::datapath_of(*isa, data_bus_bytes);
      const auto assembled_figure = pep::ucode::parse(source->contents(), datapath);
      if (!assembled_figure.errors.empty())
        FAIL("Errors in " + nameAsStd + " microassembly: " + join_errors(assembled_figure));
      // Check that all tests assemble too
      for (auto io : figure->tests()) {
        QString input = QString::fromStdString(io->input).replace(lf, "");
        const auto assembled_test = pep::ucode::parse(input.toStdString(), datapath);
        if (!assembled_test.errors.empty()) FAIL("Errors in tests assembly: " + join_errors(assembled_test));
      }
      if (figure->is_problem()) continue;
      execute(*isa, data_bus_bytes, nameAsStd, assembled_figure, *figure);
    }
  }
}
