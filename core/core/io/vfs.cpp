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

#include "core/io/vfs.hpp"
#include <algorithm>
#include <filesystem>
#include <utility>

namespace pepp::bts {

void VirtualFS::add_file(std::string_view path, std::string contents) {
  add_file(path, std::make_shared<const std::string>(std::move(contents)));
}

void VirtualFS::add_file(std::string_view path, std::shared_ptr<const std::string> contents) {
  _files[normalize_path(path)] = std::move(contents);
}

void VirtualFS::set_fallback(const FilesystemProvider &provider) { _fallback = &provider; }

bool VirtualFS::exists(std::string_view path) const { return read_file(path) != nullptr; }

std::shared_ptr<const std::string> VirtualFS::read_file(std::string_view path) const {
  auto key = normalize_path(path);
  if (auto it = _files.find(key); it != _files.end()) return it->second;
  else if (!_fallback) return nullptr;
  else if (auto data = _fallback->read_file(key))
    return _files[key] = std::make_shared<const std::string>(std::move(*data));
  else return nullptr;
}

std::string VirtualFS::normalize_path(std::string_view path) {
  if (path.empty()) return {};
  std::string posix(path);
  std::replace(posix.begin(), posix.end(), '\\', '/');
  return std::filesystem::path(std::move(posix)).lexically_normal().generic_string();
}

} // namespace pepp::bts
