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

#include <QRegularExpression>
#include <catch.hpp>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>
#include "compare-shared.hpp"
#include "core/resources/figures/builtin_registry.hpp"
#include "help/builtins/figure_wrappers.hpp"
#include "toolchain/helpers/asmb.hpp"
#include "toolchain/macro/registry.hpp"

// Compares the new assembler's bytes against pas's, per address, for the CS5E figures and OS. pas assembles the book's
// OS, while the new assembler links the OS rewritten for linker scripts (os:nu).
namespace {
static const auto lf = QRegularExpression("\r");

QString text_of(const pepp::Figure &figure) {
  return QString::fromStdString(figure.find_fragment("pep")->contents()).replace(lf, "");
}

// pas's bytes are contiguous from the program's lowest address.
std::map<u32, u8> bytes_of_pas(const QList<quint8> &bytes, u32 offset) {
  std::map<u32, u8> ret;
  for (qsizetype it = 0; it < bytes.size(); it++) ret[offset + it] = bytes[it];
  return ret;
}

pepp::tc::ExecutableResult link_core(const std::string &source, std::optional<pepp::link::LinkInput> input) {
  pepp::tc::ExecutableSpec spec;
  spec.sources.push_back({"source.pep", pepp::tc::Pep9DriverConfig{}, {}, source});
  if (input) spec.link.inputs.push_back(std::move(*input));
  auto result = pepp::tc::assemble_and_link(std::move(spec));
  report_diagnostics(result);
  REQUIRE(result.ok());
  return result;
}
} // namespace

TEST_CASE("Pep/9 new assembler matches pas", "[scope:core][scope:core.langs][kind:e2e][arch:pep9]") {
  auto bookReg = pepp::BuiltinRegistry(builtins::QtFilesystemProvider::create());
  auto book = bookReg.find_book("Computer Systems, 5th Edition");
  REQUIRE(book != nullptr);
  // CS5E has no macros.
  auto reg = QSharedPointer<macro::Registry>::create();

  const auto nu = book->find_figure("os", "nu");
  REQUIRE(nu != nullptr);
  const auto linked_os =
      link_core(text_of(*nu).toStdString(),
                pepp::link::LinkInput{pepp::link::LinkInput::Script{parse_script(nu->find_fragment("ld")->contents())}});

  SECTION("CS5E OS") {
    const auto os = book->find_figure("os", "pep9os");
    REQUIRE(os != nullptr);
    helpers::AsmHelper helper(reg, text_of(*os), pepp::Architecture::PEP9);
    REQUIRE(helper.assemble());
    const auto bytes = helper.bytes(true);
    // The OS ends in .BURN 0xFFFF, so its last byte is at 0xFFFF.
    const auto pas = bytes_of_pas(bytes, 0x1'0000 - bytes.size());
    const auto core = linked_bytes(linked_os);
    INFO("first difference " << first_difference(pas, core));
    CHECK(pas == core);
  }

  for (auto &figure : book->figures()) {
    if (figure->is_os() || !figure->has_fragment("pep") || !figure->default_os()) continue;
    DYNAMIC_SECTION("Figure " << figure->name_chapter() << "." << figure->name_figure()) {
      helpers::AsmHelper helper(reg, text_of(*figure->default_os()), pepp::Architecture::PEP9);
      helper.setUserText(text_of(*figure));
      REQUIRE(helper.assemble());
      const auto pas = bytes_of_pas(helper.bytes(false), 0);
      // Like -R, take the OS's symbols without its sections.
      const auto user = link_core(text_of(*figure).toStdString(), pepp::link::LinkInput{linked_os.open(), true});
      const auto core = linked_bytes(user);
      INFO("first difference " << first_difference(pas, core));
      CHECK(pas == core);
    }
  }
}
