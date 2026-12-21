/*
 * Copyright (c) 2024-2026 J. Stanley Warford, Matthew McRaven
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

#include "./about.hpp"
#include <catch.hpp>
#include <fmt/format.h>
#include <iostream>
#include <string_view>
#include "core/resources/about/about.hpp"
#include "core/version.hpp"

namespace {
void print_indented_lines(std::string_view text, std::string_view indent) {
  auto lines = Catch::TextFlow::Column(std::string{text});
  lines.width(72);
  for (const auto &line : lines) {
    std::cout << indent;
    for (char ch : line) {
      std::cout << ch;
      if (ch == '\n') std::cout << indent;
    }
    std::cout << "\n";
  }
}
} // namespace

AboutTask::AboutTask() {}

int AboutTask::run() {
  std::cout << fmt::format("Pepp Terminal, Version {}.{}.{}", about::g_MAJOR_VERSION(), about::g_MINOR_VERSION(),
                           about::g_PATCH_VERSION());
  std::cout << "\n\nReport issues or check for updates:\n";
  std::cout << "\t" << pepp::about::project_repo_url() << "\n\n";
  std::cout << "Authors:\n";
  for (const auto &maintainer : pepp::about::maintainers())
    std::cout << "\t" << maintainer.name << " <" << maintainer.email << "> \n";
  std::cout << "\nLicensing:\n";
  print_indented_lines(pepp::about::license_notice(), "\t");
  std::cout << "\n";
  print_indented_lines("For further licensing info, execute this program with the `license` subcommand.\n", "\t");
  return 0;
}
