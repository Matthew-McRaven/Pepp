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
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>

namespace pepp::tc::c {

// In-memory file store and include resolve. Allows the compiler to work on files not backed by the disk (e.g., from
// Qt's resource system).
class VirtualFS {
public:
  using FallbackFn = std::function<std::optional<std::string>(std::string_view)>;

  void add_file(std::string_view path, std::string contents);
  void add_file(std::string_view path, std::shared_ptr<const std::string> contents);
  // Register an optional reader consulted when an in-memory entry is absent.
  void set_fallback(FallbackFn fn);

  bool exists(std::string_view path) const;
  // Returns nullptr if path does not exist in memory or via the fallback reader.
  std::shared_ptr<const std::string> read(std::string_view path) const;

  // A header found by resolve_include.
  struct IncludeMatch {
    std::string path;
    // Index into quote_dirs followed by system_dirs, or nullopt if the header path is absolute or beside the includer.
    std::optional<std::size_t> search_index;
  };
  // Searches from first_search_index if set, else the includer's directory and quote_dirs if quoted, then system_dirs.
  std::optional<IncludeMatch> resolve_include(std::string_view header, std::string_view includer_path,
                                              std::span<const std::string> quote_dirs,
                                              std::span<const std::string> system_dirs, bool is_angled,
                                              std::optional<std::size_t> first_search_index = std::nullopt) const;

  // Collapse '.', '..', backslashes, and duplicate slashes into a canonical POSIX path.
  static std::string normalize_path(std::string_view path);

private:
  std::unordered_map<std::string, std::shared_ptr<const std::string>> _files;
  FallbackFn _fallback;
};

} // namespace pepp::tc::c
