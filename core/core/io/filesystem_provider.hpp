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
#pragma once

#include <optional>
#include <string>
#include <vector>

namespace pepp::bts {

// A source of files addressed by path (e.g., a directory or a TAR archive).
struct FilesystemProvider {
  virtual ~FilesystemProvider() = default;
  virtual std::string join(const std::string &path, const std::string &parent) const = 0;
  virtual std::string dir_of(const std::string &path) const = 0;
  // Returns nullopt if reading the file fails.
  virtual std::optional<std::string> read_file(const std::string &path) const = 0;
  // Returns the root-relative paths of a directory's files and subdirectories. Returns nothing for a file.
  virtual std::vector<std::string> enumerate_files(const std::string &directory) const = 0;
};

} // namespace pepp::bts
