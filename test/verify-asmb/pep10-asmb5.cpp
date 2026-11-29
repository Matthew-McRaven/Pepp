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
#include <memory>
#include <regex>
#include <string>
#include <utility>
#include "core/driver/executable.hpp"
#include "core/langs/asmb/debug_line.hpp"
#include "core/langs/asmb/diagnostic_table.hpp"
#include "core/langs/ldscript/parser.hpp"
#include "core/link/diagnostics_describe.hpp"
#include "core/resources/figures/book.hpp"
#include "core/resources/figures/builtin_registry.hpp"
#include "help/builtins/figure_wrappers.hpp"

namespace {
// Book macros still use the old assembler's $N arguments. Convert to \argN for the new parser.
void add_book_macros(const pepp::Book &book, pepp::tc::MacroRegistry &registry) {
  static const std::regex positional(R"(\$([0-9]+))");
  for (const auto &file : book.macros()) {
    if (file->arch != pepp::Architecture::PEP10) continue;
    auto definition = std::make_shared<pepp::tc::MacroDefinition>();
    definition->name = file->name.starts_with("@") ? file->name : "@" + file->name;
    for (int it = 1; it <= file->argcount; it++) definition->arguments.push_back({.name = "arg" + std::to_string(it)});
    definition->body = std::regex_replace(file->body, positional, R"(\arg$1)");
    registry.insert(definition);
  }
}
} // namespace

// Assemble and link every CS6E ASMB5 figure using the new assembler.
TEST_CASE("CS6E ASMB5 figures with the new assembler", "[scope:core][scope:core.driver][kind:e2e][arch:pep10]") {
  using namespace pepp::tc;
  auto books = pepp::BuiltinRegistry(builtins::QtFilesystemProvider::create());
  const auto book = books.find_book("Computer Systems, 6th Edition");
  REQUIRE(book != nullptr);
  const auto os_figure = book->find_figure("os", "nuos");
  REQUIRE(os_figure != nullptr);
  auto book_macros = std::make_shared<MacroRegistry>();
  add_book_macros(*book, *book_macros);
  // The OS's script places it at the top of memory.
  DiagnosticTable diag;
  auto os_script = ldscript::parse(diag, os_figure->find_fragment("ld")->contents());
  REQUIRE(diag.count() == 0);
  ExecutableSpec os_spec;
  // The OS inserts its own definitions, so it gets a child of the book's registry.
  const Pep10DriverConfig os_config{.macros = std::make_shared<MacroRegistry>(book_macros)};
  os_spec.sources.push_back({os_figure->name_full(), os_config, {}, os_figure->find_fragment("pep")->contents()});
  os_spec.link.inputs.push_back({pepp::link::LinkInput::Script{std::move(os_script)}});
  auto os = assemble_and_link(std::move(os_spec));
  for (const auto &[_, diagnostic] : os.assemblies[0].diagnostics) UNSCOPED_INFO("OS: " << diagnostic.message);
  if (os.link)
    for (const auto &diagnostic : os.link->diagnostics)
      UNSCOPED_INFO("OS: " << pepp::link::describe(*os.link, diagnostic));
  REQUIRE(os.ok());
  // User programs read the OS's macros (e.g., @DECI) from its .debug_macro.
  const auto os_macros = read_macro_registry(os.open(), book_macros);
  REQUIRE(os_macros);

  for (const auto &figure : book->figures()) {
    if (figure->level() != pepp::Abstraction::ASMB5 || figure->is_os() || !figure->has_fragment("pep")) continue;
    DYNAMIC_SECTION("Figure " << figure->name_chapter() << "." << figure->name_figure()) {
      // A fresh registry per figure, so that one figure's .MACRO cannot leak into the next.
      auto macros = std::make_shared<MacroRegistry>(*os_macros);
      ExecutableSpec spec;
      spec.sources.push_back({figure->name_full(), Pep10DriverConfig{.macros = macros}, {},
                              figure->find_fragment("pep")->contents()});
      spec.link.inputs.push_back({pepp::link::LinkInput::Script{pepp::link::pep10_user_script()}});
      spec.link.inputs.push_back({os.open(), true});
      auto result = assemble_and_link(std::move(spec));
      for (const auto &[_, diagnostic] : result.assemblies[0].diagnostics) UNSCOPED_INFO(diagnostic.message);
      if (result.link)
        for (const auto &diagnostic : result.link->diagnostics)
          UNSCOPED_INFO(pepp::link::describe(*result.link, diagnostic));
      CHECK(result.ok());
    }
  }
}
