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

#include <cstddef>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include "core/io/filesystem_provider.hpp"

namespace pepp::bts {

// An in-memory file store (e.g., for Qt resources).
class VirtualFS {
public:
  void add_file(std::string_view path, std::string contents);
  void add_file(std::string_view path, std::shared_ptr<const std::string> contents);
  // A path is read from the provider once, then cached. The provider must outlive the VirtualFS.
  void set_fallback(const FilesystemProvider &provider);

  bool exists(std::string_view path) const;
  // Returns nullptr if neither memory nor the fallback provider has the path.
  std::shared_ptr<const std::string> read_file(std::string_view path) const;

  // Collapse '.', '..', backslashes, and duplicate slashes into a canonical POSIX path.
  static std::string normalize_path(std::string_view path);

private:
  mutable std::unordered_map<std::string, std::shared_ptr<const std::string>> _files;
  const FilesystemProvider *_fallback = nullptr;
};

} // namespace pepp::bts
