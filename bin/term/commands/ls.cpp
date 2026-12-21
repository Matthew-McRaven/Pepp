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
#include <iostream>
#include <ranges>
#include "../shared.hpp"
#include "core/driver/figure_build.hpp"
#include "core/resources/figures/book.hpp"
#include "core/resources/figures/builtin_registry.hpp"
#include "core/resources/figures/figure.hpp"
#include "core/resources/figures/tar_filesystem_provider.hpp"
#include "fmt/ranges.h"

ListTask::ListTask(int ed, QObject *parent) : Task(parent), ed(ed) {}

void ListTask::run() {
  using namespace Qt::StringLiterals;
  pepp::BuiltinRegistry books(pepp::TarFilesystemProvider::embedded());
  auto book = books.find_book(pepp::edition_name(ed));
  if (book == nullptr) return emit finished(1);
  auto figures = book->figures();
  auto problems = book->problems();
  const auto root = pepp::tc::pep10_book_macros(*book);
  if (!root) {
    std::cerr << root.error() << std::endl;
    return emit finished(1);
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
      std::cout
          << u"%1.%2"_s.arg(figure->name_chapter(), figure->name_figure()).leftJustified(maxFigWidth + 2).toStdString();
      if (this->showTestCount) std::cout << u"%1"_s.arg(figure->tests().size(), -4).toStdString();
      std::cout << fmt::format("{}", fmt::join(figure->named_fragments() | std::views::keys, ", "));
      std::cout << std::endl;
    }
  }

  if (problems.size() > 0 && this->showProbs) {
    std::cout << "\nProblems: \n";
    for (auto &problem : problems) {
      std::cout << u"%1.%2"_s.arg(problem->name_chapter(), problem->name_figure())
                       .leftJustified(maxFigWidth + 2)
                       .toStdString();
      if (this->showTestCount) std::cout << u"%1"_s.arg(problem->tests().size(), -4).toStdString();
      std::cout << fmt::format("{}", fmt::join(problem->named_fragments() | std::views::keys, ", "));
      std::cout << std::endl;
    }
  }

  if (!macros.empty() && this->showMacros) {
    std::cout << "\nMacros: \n";
    for (const auto &macro : macros)
      std::cout << u"%1"_s.arg(macro->name).leftJustified(maxMacroWidth + 2).toStdString() << macro->arguments.size()
                << std::endl;
  }
  return emit finished(0);
}
