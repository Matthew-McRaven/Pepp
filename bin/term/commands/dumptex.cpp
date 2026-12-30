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

#include "dumptex.hpp"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <spdlog/spdlog.h>
#include <system_error>
#include "core/math/bitmanip/strings.hpp"
#include "core/resources/figures/book.hpp"
#include "core/resources/figures/figure.hpp"
#include "core/resources/figures/fragment.hpp"
#include "core/resources/figures/registry_toolchains.hpp"
#include "core/resources/tar_filesystem_provider.hpp"

DumpTexTask::DumpTexTask(std::string dir) : _dir(std::move(dir)) {}

int DumpTexTask::run() {
  const std::filesystem::path base_output_path(_dir);
  std::error_code ec;
  if (!std::filesystem::exists(base_output_path, ec)) {
    std::cerr << "Output directory does not exist: " << base_output_path.string() << std::endl;
    return 1;
  }
  auto books = pepp::registry_with_toolchains(pepp::TarFilesystemProvider::embedded());
  auto book = books->find_book(pepp::edition_name(6));
  if (book == nullptr) return 1;

  for (const auto &figure : book->figures()) {
    for (const auto &element : figure->fragments()) {
      if (element->export_path.empty()) continue;
      const auto disk_path = base_output_path / element->export_path;
      const auto raw = element->contents();
      const auto trimmed = bits::rtrimmed_view(raw);
      std::ofstream file(disk_path, std::ios::trunc);
      if (!file) {
        std::cerr << "Failed to open file for writing: " << disk_path.string() << std::endl;
        return 1;
      }
      SPDLOG_DEBUG("Writing to file: {}", disk_path.string());
      file << trimmed << "\n";
    }
  }

  return 0;
}
