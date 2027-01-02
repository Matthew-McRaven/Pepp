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
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include "core/compile/source/location.hpp"
#include "core/ds/opaque_handle.hpp"
#include "core/ds/string_compare.hpp"

namespace pepp::tc::support {
// A file handle in a SourceFileTable. The default-constructed handle is invalid.
using SourceFileID = bts::OpaqueHandle<struct SourceFileTag, u32>;

struct SourceLocation {
  SourceFileID file;
  LocationInterval span;
  // One-based line at the start of the span. Zero marks an invalid start.
  u32 physical_line() const noexcept {
    const auto start = span.lower();
    return start.valid() ? start.row + 1 : 0;
  }
  auto operator<=>(const SourceLocation &) const = default;
  bool operator==(const SourceLocation &) const = default;
};

// A location as renumbered and renamed by directives (e.g., #line, .loc). Its line is one-based.
struct PresumedLocation {
  SourceFileID file;
  u32 line;
};

// Files read while translating a single program.
class SourceFileTable {
public:
  // Return the existing id for a name, only inserting if no such file exists. Inserted files begin without contents.
  SourceFileID find_or_add(std::string name);
  // As above, but set the contents if the file has none.
  SourceFileID find_or_add(std::string name, std::shared_ptr<const std::string> text);
  // Copy text into the file and return true. If the file already has contents, do not modify them and return false.
  bool set_contents(SourceFileID id, std::string_view text);
  // As above, but share the text. Callers must not pass a null pointer.
  bool set_contents(SourceFileID id, std::shared_ptr<const std::string> text);
  // True once set_contents has been called for a given file.
  bool has_contents(SourceFileID id) const;
  // Returns an invalid ID if the table does not contain the named file.
  SourceFileID find(std::string_view name) const;
  std::string_view name(SourceFileID id) const;
  bool contains(SourceFileID id) const;
  // Returns an empty view until set_contents(). Views are valid until SourceFileTable is destroyed.
  std::string_view contents(SourceFileID id) const;
  std::size_t size() const;

private:
  struct File {
    std::string name;
    std::shared_ptr<const std::string> contents;
  };
  const File &at(SourceFileID id) const;
  File &at(SourceFileID id);

  // Must be a deque, since name() may return a view of characters stored inside a File.
  std::deque<File> _files;
  std::unordered_map<std::string, SourceFileID, bts::cs_hash, bts::cs_eq> _by_name;
};
} // namespace pepp::tc::support
