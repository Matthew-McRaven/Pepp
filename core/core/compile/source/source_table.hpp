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
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>
#include "core/compile/source/location.hpp"
#include "core/ds/opaque_handle.hpp"

namespace pepp::tc::support {
// A file handle in a SourceFileTable. The default-constructed handle is invalid.
using SourceFileID = pepp::OpaqueHandle<struct SourceFileTag, u32>;

struct SourceLocation {
  SourceFileID file;
  LocationInterval span;
  auto operator<=>(const SourceLocation &) const = default;
  bool operator==(const SourceLocation &) const = default;
};

// The files seen while translating one program. e.g., a translation unit and its included headers
class SourceFileTable {
public:
  // Return the existing handle if the table already holds name, ignoring contents.
  // Allows repeated includes to share an ID.
  SourceFileID add(std::string name, std::shared_ptr<const std::string> contents);
  // Return a new handle even if the table already holds name. find() never returns that handle.
  // Needed for generated text (e.g., a ## result), which may reuse a name with different contents.
  SourceFileID append(std::string name, std::shared_ptr<const std::string> contents);
  std::optional<SourceFileID> find(std::string_view name) const;
  // ID must be from this table.
  std::string_view name(SourceFileID id) const;
  std::shared_ptr<const std::string> contents(SourceFileID id) const;
  std::size_t size() const;

private:
  struct File {
    std::string name;
    std::shared_ptr<const std::string> contents;
  };
  const File &at(SourceFileID id) const;

  std::vector<File> _files;
  std::unordered_map<std::string, SourceFileID> _by_name;
};
} // namespace pepp::tc::support
