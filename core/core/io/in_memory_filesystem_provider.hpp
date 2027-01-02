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

#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>
#include "core/io/filesystem_provider.hpp"

namespace pepp::bts {

// A mutable filesystem in memory (e.g., for the standard headers), with an optional fallback.
class InMemoryFilesystemProvider : public FilesystemProvider {
public:
  void add_file(std::string_view path, std::string contents);
  void add_file(std::string_view path, std::shared_ptr<const std::string> contents);
  // A path is read from the provider once, then cached. The provider must outlive this object.
  void set_fallback(const FilesystemProvider &provider);

  std::shared_ptr<const std::string> read_file(const std::string &path) const override;
  std::vector<std::string> enumerate_files(const std::string &directory) const override;

  // Collapse '.', '..', backslashes, and duplicate slashes into a canonical POSIX path.
  static std::string normalize_path(std::string_view path);

private:
  // Indexed by normalized path.
  mutable std::unordered_map<std::string, std::shared_ptr<const std::string>> _files;
  const FilesystemProvider *_fallback = nullptr;
};

} // namespace pepp::bts
