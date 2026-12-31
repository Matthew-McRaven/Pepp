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

#include "core/io/disk_filesystem_provider.hpp"
#include <algorithm>
#include <fstream>
#include <iterator>
#include <system_error>
#include <utility>

namespace pepp::bts {

DiskFilesystemProvider::DiskFilesystemProvider(std::filesystem::path base_path) : _base(std::move(base_path)) {}

std::optional<std::filesystem::path> DiskFilesystemProvider::resolve(const std::string &path) const {
  if (_base.empty()) return path;
  std::error_code ec;
  const auto base = std::filesystem::weakly_canonical(_base, ec);
  if (ec) return std::nullopt;
  // Appending an absolute path replaces the base.
  const auto target = std::filesystem::weakly_canonical(base / path, ec);
  if (ec || std::mismatch(base.begin(), base.end(), target.begin(), target.end()).first != base.end())
    return std::nullopt;
  return target;
}

std::shared_ptr<const std::string> DiskFilesystemProvider::read_file(const std::string &path) const {
  const auto resolved = resolve(path);
  std::error_code ec;
  // On POSIX, is_open() is also true for a directory.
  if (!resolved || !std::filesystem::is_regular_file(*resolved, ec)) return nullptr;
  std::ifstream file(*resolved, std::ios::binary);
  if (!file.is_open()) return nullptr;
  return std::make_shared<const std::string>(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
}

std::vector<std::string> DiskFilesystemProvider::enumerate_files(const std::string &directory) const {
  const auto resolved = resolve(directory);
  std::error_code ec;
  if (!resolved || !std::filesystem::is_directory(*resolved, ec)) return {};
  std::vector<std::string> children;
  for (const auto &entry : std::filesystem::directory_iterator(*resolved, ec)) {
    const auto rel = std::filesystem::proximate(entry.path(), _base, ec);
    if (!ec) children.push_back(rel.generic_string());
  }
  std::ranges::sort(children);
  return children;
}

} // namespace pepp::bts
