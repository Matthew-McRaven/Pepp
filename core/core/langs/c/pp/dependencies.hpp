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

#include <span>
#include <string>
#include <string_view>
#include <vector>
#include "core/compile/source/source_table.hpp"

namespace pepp::tc::c {

struct Dependency {
  support::SourceFileID file;
  // True if only -isystem directories and system headers supplied the file.
  bool is_system = false;
};

// The main file, then each file read by #include or #embed, in order of first use.
class DependencyCollector {
public:
  void reset(support::SourceFileID main_file);
  void add(support::SourceFileID file, bool is_system);
  // Returns false for a file not in the list.
  bool is_system(support::SourceFileID file) const;
  std::span<const Dependency> files() const noexcept { return _files; }

private:
  std::vector<Dependency> _files;
};

struct DependencyOutputOptions {
  // Copied to the rule unquoted.
  std::vector<std::string> targets;
  bool include_system_headers = false;
  // Add an empty rule for each file but the main one. Without it, make fails after a header is deleted.
  bool use_phony_targets = false;
};

// Escapes the characters of a file name that are special in a makefile, as GCC does.
std::string quote_make_name(std::string_view name);
// Returns a make rule with the files as prerequisites of the targets. The first file must be the main one.
std::string to_make_rule(const support::SourceFileTable &sources, std::span<const Dependency> files,
                         const DependencyOutputOptions &options);

} // namespace pepp::tc::c
