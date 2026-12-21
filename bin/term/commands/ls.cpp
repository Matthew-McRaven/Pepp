/*
 * Copyright (c) 2023-2026 J. Stanley Warford, Matthew McRaven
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

#include "ls.hpp"
#include <algorithm>
#include <fmt/format.h>
#include <iostream>
#include <ranges>
#include "../shared.hpp"
#include "core/driver/figure_build.hpp"
#include "core/resources/figures/book.hpp"
#include "core/resources/figures/builtin_registry.hpp"
#include "core/resources/figures/figure.hpp"
#include "core/resources/figures/tar_filesystem_provider.hpp"
#include "fmt/ranges.h"

ListTask::ListTask(int ed) : ed(ed) {}

int ListTask::run() {
  pepp::BuiltinRegistry books(pepp::TarFilesystemProvider::embedded());
  auto book = books.find_book(pepp::edition_name(ed));
  if (book == nullptr) return 1;
  auto figures = book->figures();
  auto problems = book->problems();
  const auto root = pepp::tc::pep10_book_macros(*book);
  if (!root) {
    std::cerr << root.error() << std::endl;
    return 1;
  }
  std::vector<std::shared_ptr<const pepp::tc::MacroDefinition>> macros;
  for (const auto &record : (*root)->records()) macros.push_back(record.definition);
  std::ranges::sort(macros, {}, &pepp::tc::MacroDefinition::name);

  // Prevent figure name from overlapping with file types. See #305.
  int maxFigWidth = 10;
  for (auto &figure : figures)
    maxFigWidth =
        std::max<int>(figure->name_chapter().length() + 1 /*.*/ + figure->name_figure().length(), maxFigWidth);
  for (auto &problem : problems)
    maxFigWidth =
        std::max<int>(problem->name_chapter().length() + 1 /*.*/ + problem->name_figure().length(), maxFigWidth);

  int maxMacroWidth = 6;
  for (const auto &macro : macros) maxMacroWidth = std::max<int>(macro->name.length(), maxMacroWidth);
  if (this->showFigs) {
    std::cout << "Figures: " << std::endl;
    for (auto &figure : figures) {
      const auto label = fmt::format("{}.{}", figure->name_chapter(), figure->name_figure());
      std::cout << fmt::format("{:<{}}", label, maxFigWidth + 2);
      if (this->showTestCount) std::cout << fmt::format("{:<4}", figure->tests().size());
      std::cout << fmt::format("{}", fmt::join(figure->named_fragments() | std::views::keys, ", "));
      std::cout << std::endl;
    }
  }

  if (problems.size() > 0 && this->showProbs) {
    std::cout << "\nProblems: \n";
    for (auto &problem : problems) {
      const auto label = fmt::format("{}.{}", problem->name_chapter(), problem->name_figure());
      std::cout << fmt::format("{:<{}}", label, maxFigWidth + 2);
      if (this->showTestCount) std::cout << fmt::format("{:<4}", problem->tests().size());
      std::cout << fmt::format("{}", fmt::join(problem->named_fragments() | std::views::keys, ", "));
      std::cout << std::endl;
    }
  }

  if (!macros.empty() && this->showMacros) {
    std::cout << "\nMacros: \n";
    for (const auto &macro : macros)
      std::cout << fmt::format("{:<{}}{}", macro->name, maxMacroWidth + 2, macro->arguments.size()) << std::endl;
  }
  return 0;
}
