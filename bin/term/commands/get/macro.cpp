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

#include "macro.hpp"
#include <iostream>
#include "../../shared.hpp"
#include "core/driver/figure_build.hpp"
#include "core/resources/figures/book.hpp"
#include "core/resources/figures/builtin_registry.hpp"
#include "core/resources/figures/tar_filesystem_provider.hpp"

GetMacroTask::GetMacroTask(int ed, std::string name, QObject *parent) : Task(parent), ed(ed), name(name) {}

void GetMacroTask::run() {
  pepp::BuiltinRegistry books(pepp::TarFilesystemProvider::embedded());
  const auto book = books.find_book(pepp::edition_name(ed));
  if (book == nullptr) return emit finished(1);
  const auto macros = pepp::tc::pep10_book_macros(*book);
  if (!macros) {
    std::cerr << macros.error() << std::endl;
    return emit finished(1);
  }
  const auto target = name.starts_with("@") ? name : "@" + name;
  const auto macro = (*macros)->find(target);
  if (macro == nullptr) return emit finished(1);
  std::cout << pepp::tc::format_macro_definition(*macro);
  return emit finished(0);
}
