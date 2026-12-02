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

#include <QRegularExpression>
#include <catch.hpp>
#include <map>
#include <memory>
#include <optional>
#include "compare-shared.hpp"
#include "core/langs/asmb/debug_macro.hpp"
#include "pep10-shared.hpp"
#include "toolchain/pas/ast/generic/attr_sec.hpp"
#include "toolchain/pas/operations/generic/combine.hpp"
#include "toolchain/pas/operations/pepp/bytes.hpp"

// Compares the new toolchain's bytes against pas's, per address, for the CS6E OSes and ASMB5 figures. pas assembles the
// book's OS, while the new assembler links the OS rewritten for linker scripts (os:nuos, os:nubm).
namespace {
static const auto lf = QRegularExpression("\r");

QString text_of(const pepp::Figure &figure) {
  return QString::fromStdString(figure.find_fragment("pep")->contents()).replace(lf, "");
}

// Assemble os and, if given, user with pas. Returns the bytes of user if given, otherwise those of os.
// Reads zero-filled sections as zeros, which is the behavior of the loader.
std::map<u32, u8> pas_bytes(std::shared_ptr<const pepp::Book> book, const QString &os, std::optional<QString> user) {
  // A fresh registry per call, since assembling the OS registers its .SCALL macros.
  auto reg = QSharedPointer<macro::Registry>::create();
  loadBookMacros(book, reg);
  QList<QPair<QString, pas::driver::pep10::Features>> targets = {{os, {.isOS = true}}};
  if (user) targets.push_back({*user, {.isOS = false}});
  auto pipeline = pas::driver::pep10::pipeline<pas::driver::ANTLRParserTag>(targets, reg);
  REQUIRE(pipeline->assemble(pas::driver::pep10::Stage::End));
  auto target = pipeline->pipelines[user ? 1 : 0].first;
  auto root = target->bodies[pas::driver::repr::Nodes::name].value<pas::driver::repr::Nodes>().value;
  REQUIRE(pas::ops::generic::collectErrors(*root).size() == 0);
  pas::obj::pep10::combineSections(*root);

  std::map<u32, u8> ret;
  for (const auto &section : pas::ast::children(*root)) {
    const auto traits = pas::ops::generic::detail::getTraits(*section);
    if (section->get<pas::ast::generic::SectionFlags>().value.Z)
      for (quint64 it = 0; it < traits.size; it++) ret[static_cast<u32>(traits.base + it)] = 0;
    else {
      const auto bytes = pas::ops::pepp::toBytes<isa::Pep10>(*section);
      REQUIRE(quint64(bytes.size()) == traits.size);
      for (qsizetype it = 0; it < bytes.size(); it++) ret[static_cast<u32>(traits.base + it)] = bytes[it];
    }
  }
  return ret;
}
} // namespace

TEST_CASE("Pep/10 new toolchain matches pas", "[scope:core][scope:core.driver][kind:e2e][arch:pep10]") {
  using namespace pepp::tc;
  auto books = pepp::BuiltinRegistry(builtins::QtFilesystemProvider::create());
  const auto book = books.find_book("Computer Systems, 6th Edition");
  REQUIRE(book != nullptr);
  auto book_macros = std::make_shared<MacroRegistry>();
  add_book_macros(*book, pepp::Architecture::PEP10, *book_macros);

  SECTION("CS6E bare-metal OS") {
    const auto old_os = book->find_figure("os", "pep10baremetal");
    const auto new_os = book->find_figure("os", "nubm");
    REQUIRE(old_os != nullptr);
    REQUIRE(new_os != nullptr);
    const auto pas = pas_bytes(book, text_of(*old_os), std::nullopt);
    const auto core = linked_bytes(link_pep10_os(*new_os, book_macros));
    INFO("first difference " << first_difference(pas, core));
    CHECK(pas == core);
  }

  // Every ASMB5 figure defaults to os:pep10os, so its user program links against os:nuos.
  const auto old_os = book->find_figure("os", "pep10os");
  const auto new_os = book->find_figure("os", "nuos");
  REQUIRE(old_os != nullptr);
  REQUIRE(new_os != nullptr);
  const auto os = link_pep10_os(*new_os, book_macros);
  const auto os_macros = read_macro_registry(os.open(), book_macros);
  REQUIRE(os_macros);

  SECTION("CS6E full OS") {
    const auto pas = pas_bytes(book, text_of(*old_os), std::nullopt);
    const auto core = linked_bytes(os);
    INFO("first difference " << first_difference(pas, core));
    CHECK(pas == core);
  }

  for (const auto &figure : book->figures()) {
    if (figure->level() != pepp::Abstraction::ASMB5 || figure->is_os() || !figure->has_fragment("pep")) continue;
    DYNAMIC_SECTION("Figure " << figure->name_chapter() << "." << figure->name_figure()) {
      REQUIRE(figure->default_os() == old_os.get());
      const auto pas = pas_bytes(book, text_of(*old_os), text_of(*figure));
      const auto result = link_pep10_user(*figure, os, *os_macros);
      REQUIRE(result.ok());
      const auto core = linked_bytes(result);
      INFO("first difference " << first_difference(pas, core));
      CHECK(pas == core);
    }
  }
}
