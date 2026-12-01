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
#include "compare-shared.hpp"
#include "core/langs/asmb/debug_macro.hpp"
#include "core/resources/figures/builtin_registry.hpp"
#include "help/builtins/figure_wrappers.hpp"

// Assemble and link every CS6E ASMB5 figure using the new assembler.
TEST_CASE("CS6E ASMB5 figures with the new assembler", "[scope:core][scope:core.driver][kind:e2e][arch:pep10]") {
  using namespace pepp::tc;
  auto books = pepp::BuiltinRegistry(builtins::QtFilesystemProvider::create());
  const auto book = books.find_book("Computer Systems, 6th Edition");
  REQUIRE(book != nullptr);
  const auto os_figure = book->find_figure("os", "nuos");
  REQUIRE(os_figure != nullptr);
  auto book_macros = std::make_shared<MacroRegistry>();
  add_book_macros(*book, pepp::Architecture::PEP10, *book_macros);
  const auto os = link_pep10_os(*os_figure, book_macros);
  // User programs read the OS's macros (e.g., @DECI) from its .debug_macro.
  const auto os_macros = read_macro_registry(os.open(), book_macros);
  REQUIRE(os_macros);

  for (const auto &figure : book->figures()) {
    if (figure->level() != pepp::Abstraction::ASMB5 || figure->is_os() || !figure->has_fragment("pep")) continue;
    DYNAMIC_SECTION("Figure " << figure->name_chapter() << "." << figure->name_figure()) {
      CHECK(link_pep10_user(*figure, os, *os_macros).ok());
    }
  }
}
