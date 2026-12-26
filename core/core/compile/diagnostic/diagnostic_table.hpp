/*
 * Copyright (c) 2025-2026 J. Stanley Warford, Matthew McRaven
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

#include <map>
#include <string>
#include <vector>
#include "core/compile/diagnostic/severity.hpp"
#include "core/compile/source/source_table.hpp"
namespace pepp::tc {

// A secondary location and message for a diagnostic (e.g., the macro call that produced an error).
struct DiagnosticNote {
  support::SourceLocation where;
  std::string message;
};

// Any part of compilation / assembly / linking that can fail should take a DiagnosticTable& as their first argument.
// e.g., parsing can fail because the user entered an invalid program, while assign_addresses cannot because the
// previous passes caught all possible errors. We chose to ignore system errors (e.g., ran out of memory) to reduce the
// number of failable functions.
struct Diagnostic {
  std::string message;
  Severity severity;
  // Printed after the diagnostic, in order.
  std::vector<DiagnosticNote> notes = {};
};

// Diagnostics sorted by file, then by position within it.
class DiagnosticTable {
public:
  void add_message(support::SourceLocation where, std::string message, Severity severity);
  void add_message(support::SourceLocation where, std::string message, Severity severity,
                   std::vector<DiagnosticNote> notes);
  // Adds a diagnostic with no file.
  void add_message(support::LocationInterval where, std::string message, Severity severity);
  // Keeps this table's diagnostics first at a shared location.
  void merge(DiagnosticTable other);
  auto begin() { return _raw.cbegin(); }
  auto end() { return _raw.cend(); }
  auto begin() const { return _raw.cbegin(); }
  auto end() const { return _raw.cend(); }
  auto cbegin() const { return _raw.cbegin(); }
  auto cend() const { return _raw.cend(); }
  // Finds the diagnostics without a file that lie within i.
  auto overlapping_interval(support::LocationInterval i) const {
    auto lb = i.lower().valid() ? _raw.lower_bound({{}, i.lower()}) : _raw.cbegin();
    auto ub = i.upper().valid() ? _raw.upper_bound({{}, i.upper()}) : _raw.cend();
    return std::pair{lb, ub};
  }
  size_t count() const;
  // Number of Diagnostics at or above a given severity.
  size_t count(Severity minimum) const;

private:
  std::multimap<support::SourceLocation, Diagnostic> _raw;
};
} // namespace pepp::tc
