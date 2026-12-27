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

#include <filesystem>
#include <optional>
#include <string>
#include <vector>
#include "core/resources/figures/builtin_registry.hpp"

namespace pepp {

// BuiltinRegistry filesystem backed by a directory on disk.
class DiskFilesystemProvider : public BuiltinRegistry::FilesystemProvider {
public:
  // An empty base allows any file and resolves relative paths against the working directory.
  explicit DiskFilesystemProvider(std::filesystem::path base_path);

  std::string join(const std::string &path, const std::string &parent) const override;
  std::string dir_of(const std::string &path) const override;
  std::optional<std::string> read_file(const std::string &path) const override;
  std::vector<std::string> enumerate_files(const std::string &directory) const override;

private:
  // Returns nullopt if the canonical path falls outside a nonempty _base.
  std::optional<std::filesystem::path> resolve(const std::string &path) const;

  std::filesystem::path _base;
};

} // namespace pepp
