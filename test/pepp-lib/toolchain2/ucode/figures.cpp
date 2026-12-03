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
#include "core/arch/pep/uarch/pep.hpp"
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
template <typename CPU, typename uarch, typename regs>
void execute(CPU &cpu, auto &mem, std::string name, auto assembledFig, auto figure) {
  using namespace Qt::StringLiterals;
  auto microcode = pepp::tc::parse::microcodeFor<uarch, regs>(assembledFig);
  REQUIRE(microcode.size() > 0);
  cpu.setMicrocode(std::move(microcode));
  int num = 0;
  for (auto io : figure->tests()) {
    QString input = QString::fromStdString(io->input).replace(lf, "");
    DYNAMIC_SECTION(name << " on: " << input.toStdString()) {
      auto assembledTest = pepp::tc::parse::MicroParser<uarch, regs>(input.toStdString()).parse();
      if (assembledTest.errors.size() > 0) {
        QStringList errors;
        for (const auto &[line, error] : assembledTest.errors) errors.append(u"%1: %2"_s.arg(line).arg(error));
        FAIL("Errors in tests assembly: " + errors.join(", ").toStdString());
      }
      auto tests = pepp::tc::parse::tests<uarch, regs>(assembledTest);
      mem.clear(0);
      cpu.setConstantRegisters(figure->arch());
      cpu.applyPreconditions(tests.pre);
      for (int cycle = 0; cpu.status() == targets::pep9::mc2::CPUByteBus::Status::Ok; cycle++) cpu.clock(cycle);
      CHECK(cpu.status() == targets::pep9::mc2::CPUByteBus::Status::Halted);
      auto results = cpu.testPostconditions(tests.post);
      auto passed = std::all_of(results.cbegin(), results.cend(), [](const bool &test) { return test; });
      if (!passed) {
        std::vector<std::string> faileds;
        for (int it = 0; it < results.size(); it++)
          if (!results[it]) faileds.emplace_back(to_string(tests.post[it]));
        auto joined = fmt::format("{}", fmt::join(faileds, ", "));
        FAIL("Unit tests failed: " + joined);
      }
    }
    num++;
  }
}

} // namespace

TEST_CASE("Pep/9 Microcode Assembly & Simulation", "[scope:mc2][kind:e2e][arch:pep10][arch:pep9][tc2]") {
  using uarch1 = pepp::tc::arch::Pep9ByteBus;
  using uarch2 = pepp::tc::arch::Pep9WordBus;
  using regs = pepp::tc::arch::Pep9Registers;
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
      if (source->language == "pepcpu1") {
        auto assembledFig = pepp::tc::parse::MicroParser<uarch1, regs>(source->contents()).parse();
        if (assembledFig.errors.size() > 0) {
          QStringList errors;
          for (const auto &[line, error] : assembledFig.errors) errors.append(u"%1: %2"_s.arg(line).arg(error));
          FAIL("Errors in " + nameAsStd + " microassembly: " + errors.join(", ").toStdString());
        }
        // Check that all tests assemble too
        for (auto io : figure->tests()) {
          QString input = QString::fromStdString(io->input).replace(lf, "");
          auto assembledTest = pepp::tc::parse::MicroParser<uarch1, regs>(input.toStdString()).parse();
          if (assembledTest.errors.size() > 0) {
            QStringList errors;
            for (const auto &[line, error] : assembledTest.errors) errors.append(u"%1: %2"_s.arg(line).arg(error));
            FAIL("Errors in tests assembly: " + errors.join(", ").toStdString());
          }
        }
        if (figure->is_problem()) continue;
        execute<targets::pep9::mc2::CPUByteBus, uarch1, regs>(cpu1, mem1, nameAsStd, assembledFig, figure);
      } else if (source->language == "pepcpu2") {
        auto assembledFig = pepp::tc::parse::MicroParser<uarch2, regs>(source->contents()).parse();
        if (assembledFig.errors.size() > 0) {
          QStringList errors;
          for (const auto &[line, error] : assembledFig.errors) errors.append(u"%1: %2"_s.arg(line).arg(error));
          FAIL("Errors in " + nameAsStd + " microassembly: " + errors.join(", ").toStdString());
        }
        // Check that all tests assemble too
        for (auto io : figure->tests()) {
          QString input = QString::fromStdString(io->input).replace(lf, "");
          auto assembledTest = pepp::tc::parse::MicroParser<uarch2, regs>(input.toStdString()).parse();
          if (assembledTest.errors.size() > 0) {
            QStringList errors;
            for (const auto &[line, error] : assembledTest.errors) errors.append(u"%1: %2"_s.arg(line).arg(error));
            FAIL("Errors in tests assembly: " + errors.join(", ").toStdString());
          }
        }
        if (figure->is_problem()) continue;
        execute<targets::pep9::mc2::CPUWordBus, uarch2, regs>(cpu2, mem2, nameAsStd, assembledFig, figure);
      } else FAIL("Unrecognized microcode format: " << source->language);
    }
  }
}
