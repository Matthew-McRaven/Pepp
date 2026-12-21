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

#include "./license.hpp"
#include <catch.hpp>
#include <iostream>
#include "core/resources/about/about.hpp"

LicenseTask::LicenseTask() {}

int LicenseTask::run() {
  for (const auto &dependency : pepp::about::dependencies()) {
    std::cout << dependency.name << "\n";
    std::cout << "    URL: " << dependency.url << "\n";
    std::cout << "    License: " << dependency.license_name << "\n";
    std::cout << "    License Text:\n";
    auto lines = Catch::TextFlow::Column(dependency.license_text);
    // License-injected newlines break formatting, so re-indent after each embedded newline.
    for (const auto &line : lines) {
      std::cout << "        ";
      for (char ch : line) {
        std::cout << ch;
        if (ch == '\n') std::cout << "        ";
      }
      std::cout << "\n";
    }
    std::cout << "\n\n";
  }
  return 0;
}
