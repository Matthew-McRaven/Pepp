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

#include "core/resources/figures/disk_filesystem_provider.hpp"
#include <algorithm>
#include <fstream>
#include <iterator>
#include <spdlog/spdlog.h>
#include <system_error>

namespace pepp {

DiskFilesystemProvider::DiskFilesystemProvider(std::filesystem::path base_path) : _base(std::move(base_path)) {}

std::optional<std::filesystem::path> DiskFilesystemProvider::resolve(const std::string &path) const {
  std::error_code ec;
  const auto base = std::filesystem::weakly_canonical(_base, ec);
  if (ec) return std::nullopt;
  // Appending an absolute path replaces the base.
  const auto target = std::filesystem::weakly_canonical(base / path, ec);
  if (ec || std::mismatch(base.begin(), base.end(), target.begin(), target.end()).first != base.end())
    return std::nullopt;
  return target;
}

std::string DiskFilesystemProvider::join(const std::string &path, const std::string &parent) const {
  const std::filesystem::path child(path);
  if (child.is_absolute() || parent.empty()) return child.generic_string();
  return (std::filesystem::path(parent) / child).lexically_normal().generic_string();
}

std::string DiskFilesystemProvider::dir_of(const std::string &path) const {
  const auto resolved = resolve(path);
  if (!resolved) return {};
  std::error_code ec;
  const auto target = std::filesystem::is_regular_file(*resolved, ec) ? resolved->parent_path() : *resolved;
  const auto rel = std::filesystem::relative(target, _base, ec);
  if (ec || rel == ".") return {};
  return rel.generic_string();
}

std::optional<std::string> DiskFilesystemProvider::read_file(const std::string &path) const {
  const auto resolved = resolve(path);
  std::error_code ec;
  std::ifstream file;
  // On POSIX, is_open() is also true for a directory.
  if (resolved && std::filesystem::is_regular_file(*resolved, ec)) file.open(*resolved, std::ios::binary);
  if (!file.is_open()) {
    SPDLOG_WARN("Failed to open file {}", resolved ? resolved->string() : path);
    return std::nullopt;
  }
  std::string contents{std::istreambuf_iterator<char>(file), {}};
  // Match Qt's QIODevice::Text newline translation on CRLF checkouts.
  std::string normalized;
  normalized.reserve(contents.size());
  for (std::size_t i = 0; i < contents.size(); ++i) {
    if (contents[i] == '\r' && i + 1 < contents.size() && contents[i + 1] == '\n') continue;
    normalized.push_back(contents[i]);
  }
  return normalized;
}

std::vector<std::string> DiskFilesystemProvider::enumerate_files(const std::string &directory) const {
  const auto resolved = resolve(directory);
  std::error_code ec;
  if (!resolved || !std::filesystem::is_directory(*resolved, ec)) return {};
  std::vector<std::string> children;
  for (const auto &entry : std::filesystem::directory_iterator(*resolved, ec)) {
    const auto rel = std::filesystem::relative(entry.path(), _base, ec);
    if (!ec) children.push_back(rel.generic_string());
  }
  std::ranges::sort(children);
  return children;
}

bool DiskFilesystemProvider::using_external_figures() const { return true; }

} // namespace pepp
