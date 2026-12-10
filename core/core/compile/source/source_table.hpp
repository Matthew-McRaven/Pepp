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

#include <deque>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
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

// Files and generated text read while translating a single program.
class SourceFileTable {
public:
  // Return the existing id for a name, only inserting if no such file exists. Inserted files begin without contents.
  SourceFileID find_or_add(std::string name);
  // Unconditionally create a new handle which cannot be looked up via find().
  SourceFileID append(std::string name);
  // Copy text into the file and return true. Reject a file that already has contents, so contents() views stay valid.
  bool set_contents(SourceFileID id, std::string_view text);
  // Returns true once set_contents() runs, even if the text is empty.
  bool has_contents(SourceFileID id) const;
  // Returns the invalid handle if the table does not hold name.
  SourceFileID find(std::string_view name) const;
  // ID must be from this table.
  std::string_view name(SourceFileID id) const;
  // Returns an empty view until set_contents(). The text stays valid until the table is destroyed.
  std::string_view contents(SourceFileID id) const;
  std::size_t size() const;

private:
  struct File {
    std::string name;
    std::optional<std::string> contents;
  };
  const File &at(SourceFileID id) const;
  File &at(SourceFileID id);

  // A deque keeps File addresses stable. Due to short-string optimization, small names are stored within the File
  // object. Since contents() is a view over a subrange of _files, an append could cause previous entries to be
  // re-allocated.
  std::deque<File> _files;
  std::unordered_map<std::string, SourceFileID> _by_name;
};
} // namespace pepp::tc::support
