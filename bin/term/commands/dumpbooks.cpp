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

#include "dumpbooks.hpp"
#include <deque>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <system_error>
#include "core/resources/figures/tar_filesystem_provider.hpp"

DumpBooksTask::DumpBooksTask(std::string dir) : _dir(std::move(dir)) {}

int DumpBooksTask::run() {
  const std::filesystem::path base_output(_dir);
  std::error_code ec;
  if (!std::filesystem::exists(base_output, ec) && !std::filesystem::create_directories(base_output, ec)) {
    std::cerr << "Failed to create output directory: " << base_output.string() << "\n";
    return 1;
  }

  const auto fs = pepp::TarFilesystemProvider::embedded();
  std::deque<std::string> pending;
  for (auto &child : fs->enumerate_files("")) pending.push_back(std::move(child));

  while (!pending.empty()) {
    const std::string rel = std::move(pending.front());
    pending.pop_front();
    const auto dest = base_output / rel;

    if (auto children = fs->enumerate_files(rel); !children.empty()) {
      if (std::filesystem::exists(dest, ec) && !std::filesystem::is_directory(dest, ec)) {
        if (!std::filesystem::remove(dest, ec)) {
          std::cerr << "Failed to remove conflicting output file: " << dest.string() << "\n";
          return 1;
        }
      }
      std::filesystem::create_directories(dest, ec);
      if (ec) {
        std::cerr << "Failed to create output directory: " << dest.string() << "\n";
        return 1;
      }
      for (auto &child : children) pending.push_back(std::move(child));
    } else {
      const auto data = fs->read_file(rel);
      if (!data) {
        std::cerr << "Failed to read resource: " << rel << "\n";
        continue;
      }
      std::filesystem::create_directories(dest.parent_path(), ec);
      std::ofstream out(dest, std::ios::binary | std::ios::trunc);
      out.write(data->data(), static_cast<std::streamsize>(data->size()));
      if (!out.flush()) std::cerr << "Failed to create output file: " << dest.string() << "\n";
    }
  }

  return 0;
}
