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
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>

namespace pepp::tc::c {

// An in-memory file store, so the compiler can read files that are not on disk (e.g., from Qt's resource system).
class VirtualFS {
public:
  using FallbackFn = std::function<std::optional<std::string>(std::string_view)>;

  void add_file(std::string_view path, std::string contents);
  void add_file(std::string_view path, std::shared_ptr<const std::string> contents);
  // Set the reader for paths missing from memory. A path it supplies is read once, then cached.
  void set_fallback(FallbackFn fn);

  bool exists(std::string_view path) const;
  // Returns nullptr if neither memory nor the fallback reader has the path.
  std::shared_ptr<const std::string> read(std::string_view path) const;

  // Collapse '.', '..', backslashes, and duplicate slashes into a canonical POSIX path.
  static std::string normalize_path(std::string_view path);

private:
  mutable std::unordered_map<std::string, std::shared_ptr<const std::string>> _files;
  FallbackFn _fallback;
};

} // namespace pepp::tc::c
