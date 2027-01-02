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

#include "core/compile/diagnostic/format.hpp"
#include <fmt/format.h>
#include <iterator>

namespace pepp::tc {
namespace {

std::string_view severity_label(Severity severity) noexcept {
  switch (severity) {
  case Severity::Note: return "note";
  case Severity::Warning: return "warning";
  case Severity::Error: return "error";
  case Severity::Fatal: return "fatal error";
  }
  return "error";
}

void append_message(std::string &out, const support::SourceFileTable &sources, const support::SourceLocation &where,
                    Severity severity, std::string_view message, std::string_view default_file,
                    const PresumedLocationOf &presumed_location) {
  // A span without a file is not a position in the default file.
  const bool has_position = where.file && where.span.valid();
  support::PresumedLocation position{where.file, where.physical_line()};
  if (has_position && presumed_location) position = presumed_location(where);
  const std::string_view file = position.file ? sources.name(position.file) : default_file;
  if (has_position || !file.empty()) {
    out += file;
    if (has_position)
      fmt::format_to(std::back_inserter(out), ":{}:{}", position.line, static_cast<u32>(where.span.lower().column) + 1);
    out += ": ";
  }
  fmt::format_to(std::back_inserter(out), "{}: {}\n", severity_label(severity), message);
}

} // namespace

std::string format_diagnostics(const DiagnosticTable &diagnostics, const support::SourceFileTable &sources,
                               std::string_view default_file, Severity least_severity,
                               const PresumedLocationOf &presumed_location) {
  std::string ret;
  for (const auto &[where, diagnostic] : diagnostics) {
    if (diagnostic.severity < least_severity) continue;
    append_message(ret, sources, where, diagnostic.severity, diagnostic.message, default_file, presumed_location);
    for (const auto &note : diagnostic.notes)
      append_message(ret, sources, note.where, Severity::Note, note.message, default_file, presumed_location);
  }
  return ret;
}

} // namespace pepp::tc
