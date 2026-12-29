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
#include "core/langs/c/pp/dependencies.hpp"
#include <algorithm>
#include "core/langs/c/options.hpp"

namespace pepp::tc::c {
namespace {

// GCC's line width for make rules.
constexpr std::size_t max_column = 72;

// Appends a space and the word, after breaking the line if the word does not fit.
void append_word(std::string &out, std::string_view word) {
  // If there is no line break, npos + 1 is 0.
  const std::size_t column = out.size() - (out.rfind('\n') + 1);
  if (column + word.size() > max_column) out.append(" \\\n");
  out.push_back(' ');
  out.append(word);
}

} // namespace

void DependencyCollector::reset(support::SourceFileID main_file) { _files = {{.file = main_file}}; }

void DependencyCollector::add(support::SourceFileID file, bool is_system) {
  const auto it = std::ranges::find(_files, file, &Dependency::file);
  if (it == _files.end()) _files.push_back({.file = file, .is_system = is_system});
  else it->is_system = it->is_system && is_system;
}

bool DependencyCollector::is_system(support::SourceFileID file) const {
  const auto it = std::ranges::find(_files, file, &Dependency::file);
  return it != _files.end() && it->is_system;
}

std::string quote_make_name(std::string_view name) {
  std::string out;
  std::size_t backslashes = 0;
  for (const char c : name) {
    // In make, 2N + 1 backslashes before a space stand for N backslashes and a literal space.
    if (c == ' ' || c == '\t') out.append(backslashes + 1, '\\');
    else if (c == '#') out.push_back('\\');
    else if (c == '$') out.push_back('$');
    out.push_back(c);
    backslashes = c == '\\' ? backslashes + 1 : 0;
  }
  return out;
}

std::string to_make_rule(const support::SourceFileTable &sources, std::span<const Dependency> files,
                         const DependencyOutputOptions &options) {
  std::string rule;
  for (const auto &target : options.targets)
    if (rule.empty()) rule = target;
    else append_word(rule, target);
  rule.push_back(':');

  std::string phony_rules;
  for (const auto &dependency : files) {
    const std::string_view source_name = sources.name(dependency.file);
    // Omit compiled-in headers, since make cannot find them on disk.
    if (source_name.starts_with(builtin_include_dir)) continue;
    else if (dependency.is_system && !options.include_system_headers) continue;
    const std::string name = quote_make_name(source_name);
    append_word(rule, name);
    if (options.use_phony_targets && dependency.file != files.front().file) phony_rules.append(name).append(":\n");
  }
  return rule + '\n' + phony_rules;
}

} // namespace pepp::tc::c
