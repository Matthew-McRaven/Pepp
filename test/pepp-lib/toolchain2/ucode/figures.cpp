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

#include <catch.hpp>
#include <ranges>
#include "core/langs/ucode/pep_parser.hpp"
#include "core/langs/ucode/pep_str.hpp"
#include "core/resources/figures/book.hpp"
#include "core/resources/figures/builtin_registry.hpp"
#include "fmt/ranges.h"
#include "help/builtins/figure_wrappers.hpp"
#include "sim3/cores/pep/traced_pep9_mc2.hpp"
#include "sim3/subsystems/ram/dense.hpp"

namespace {
const auto lf = QRegularExpression("\r");
template <typename CPU> std::pair<sim::memory::Dense<quint16>, CPU> make() {
  sim::api2::device::ID id = 0;
  auto nextID = [&id]() { return id++; };
  auto desc_mem =
      sim::api2::device::Descriptor{.id = nextID(), .compatible = nullptr, .baseName = "dev", .fullName = "/dev"};
  auto span = sim::api2::memory::AddressSpan<quint16>(0, 0xffff);
  sim::memory::Dense<quint16> mem(desc_mem, span, 0);
  auto desc_cpu =
      sim::api2::device::Descriptor{.id = nextID(), .compatible = nullptr, .baseName = "cpu", .fullName = "/cpu"};
  CPU cpu(desc_cpu, nextID);
  return {std::move(mem), std::move(cpu)};
}
template <typename T> quint8 read(sim::api2::memory::Target<T> &mem, T addr) {
  quint8 value = 0;
  auto op = sim::api2::memory::Operation{.type = sim::api2::memory::Operation::Type::Application,
                                         .kind = sim::api2::memory::Operation::Kind::data};
  auto result = mem.read(addr, {&value, 1}, op);
  return value;
}
// Joins the error messages of a program with commas.
std::string join_errors(const pep::ucode::Program &program) {
  std::vector<std::string> errors;
  for (const auto &[line, error] : program.errors) errors.push_back(fmt::format("{}: {}", line, error));
  return fmt::format("{}", fmt::join(errors, ", "));
}

void execute(targets::pep9::mc2::BaseCPU &cpu, auto &mem, std::string name, const pep::ucode::Program &assembledFig,
             auto figure) {
  const auto &datapath = cpu.datapath();
  auto microcode = pep::ucode::microcode(assembledFig);
  REQUIRE(microcode.size() > 0);
  cpu.setMicrocode(std::move(microcode));
  for (auto io : figure->tests()) {
    QString input = QString::fromStdString(io->input).replace(lf, "");
    DYNAMIC_SECTION(name << " on: " << input.toStdString()) {
      const auto assembledTest = pep::ucode::parse(input.toStdString(), datapath);
      if (!assembledTest.errors.empty()) FAIL("Errors in tests assembly: " + join_errors(assembledTest));
      const auto tests = pep::ucode::collect_tests(assembledTest);
      mem.clear(0);
      cpu.setConstantRegisters(figure->arch());
      cpu.applyPreconditions(tests.pre);
      for (int cycle = 0; cpu.status() == targets::pep9::mc2::BaseCPU::Status::Ok; cycle++) cpu.clock(cycle);
      CHECK(cpu.status() == targets::pep9::mc2::BaseCPU::Status::Halted);
      auto results = cpu.testPostconditions(tests.post);
      auto passed = std::all_of(results.cbegin(), results.cend(), [](const bool &test) { return test; });
      if (!passed) {
        std::vector<std::string> faileds;
        for (int it = 0; it < results.size(); it++)
          if (!results[it]) faileds.emplace_back(pep::ucode::format(tests.post[it], datapath));
        FAIL("Unit tests failed: " + fmt::format("{}", fmt::join(faileds, ", ")));
      }
    }
  }
}

} // namespace

TEST_CASE("Pep/9 Microcode Assembly & Simulation", "[scope:mc2][kind:e2e][arch:pep10][arch:pep9][tc2]") {
  using namespace Qt::StringLiterals;
  auto fs = builtins::QtFilesystemProvider::create();
  auto bookReg = pepp::BuiltinRegistry(std::move(fs));
  auto book5 = bookReg.find_book(pepp::edition_name(5));
  auto book6 = bookReg.find_book(pepp::edition_name(6));
  REQUIRE(book5 != nullptr);
  REQUIRE(book6 != nullptr);
  auto figures5 = book5->figures(), figures6 = book6->figures();
  auto probs5 = book5->problems(), probs6 = book6->problems();
  std::vector<std::vector<std::shared_ptr<pepp::Figure>>> _combined = {figures5, probs5, figures6, probs6};
  auto [mem1, cpu1] = make<targets::pep9::mc2::CPUByteBus>();
  auto [mem2, cpu2] = make<targets::pep9::mc2::CPUWordBus>();
  cpu1.setTarget(&mem1, nullptr);
  cpu2.setTarget(&mem2, nullptr);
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
      targets::pep9::mc2::BaseCPU *cpu = nullptr;
      sim::memory::Dense<quint16> *mem = nullptr;
      if (source->language == "pepcpu1") cpu = &cpu1, mem = &mem1;
      else if (source->language == "pepcpu2") cpu = &cpu2, mem = &mem2;
      else FAIL("Unrecognized microcode format: " << source->language);
      const auto assembledFig = pep::ucode::parse(source->contents(), cpu->datapath());
      if (!assembledFig.errors.empty())
        FAIL("Errors in " + nameAsStd + " microassembly: " + join_errors(assembledFig));
      // Check that all tests assemble too
      for (auto io : figure->tests()) {
        QString input = QString::fromStdString(io->input).replace(lf, "");
        const auto assembledTest = pep::ucode::parse(input.toStdString(), cpu->datapath());
        if (!assembledTest.errors.empty()) FAIL("Errors in tests assembly: " + join_errors(assembledTest));
      }
      if (figure->is_problem()) continue;
      execute(*cpu, *mem, nameAsStd, assembledFig, figure);
    }
  }
}
