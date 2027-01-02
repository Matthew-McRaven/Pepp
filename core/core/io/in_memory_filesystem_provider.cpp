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

#include "core/io/in_memory_filesystem_provider.hpp"
#include <algorithm>
#include <filesystem>
#include <set>
#include <utility>

namespace pepp::bts {

void InMemoryFilesystemProvider::add_file(std::string_view path, std::string contents) {
  add_file(path, std::make_shared<const std::string>(std::move(contents)));
}

void InMemoryFilesystemProvider::add_file(std::string_view path, std::shared_ptr<const std::string> contents) {
  _files[normalize_path(path)] = std::move(contents);
}

void InMemoryFilesystemProvider::set_fallback(const FilesystemProvider &provider) { _fallback = &provider; }

std::shared_ptr<const std::string> InMemoryFilesystemProvider::read_file(const std::string &path) const {
  const auto key = normalize_path(path);
  if (const auto it = _files.find(key); it != _files.end()) return it->second;
  else if (!_fallback) return nullptr;
  else if (auto contents = _fallback->read_file(key)) return _files[key] = std::move(contents);
  else return nullptr;
}

std::vector<std::string> InMemoryFilesystemProvider::enumerate_files(const std::string &directory) const {
  const std::filesystem::path parent(normalize_path(directory));
  std::set<std::string> children;
  const auto add_child = [&](const std::filesystem::path &name) {
    children.insert((parent / name).lexically_normal().generic_string());
  };
  for (const auto &[path, contents] : _files) {
    const auto relative = std::filesystem::path(path).lexically_relative(parent);
    // Skip files outside the directory, whose relative path is empty, "." or starts with "..".
    if (relative.empty() || *relative.begin() == "." || *relative.begin() == "..") continue;
    add_child(*relative.begin());
  }
  // A provider may spell the directory differently (e.g., without its leading '/').
  if (_fallback)
    for (const auto &path : _fallback->enumerate_files(parent.generic_string()))
      add_child(std::filesystem::path(path).filename());
  return {children.begin(), children.end()};
}

std::string InMemoryFilesystemProvider::normalize_path(std::string_view path) {
  if (path.empty()) return {};
  std::string posix(path);
  std::replace(posix.begin(), posix.end(), '\\', '/');
  return std::filesystem::path(std::move(posix)).lexically_normal().generic_string();
}

} // namespace pepp::bts
