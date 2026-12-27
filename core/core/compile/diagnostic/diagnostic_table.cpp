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

#include "core/compile/diagnostic/diagnostic_table.hpp"
#include <algorithm>
#include <string>

void pepp::tc::DiagnosticTable::add_message(support::SourceLocation where, std::string message, Severity severity) {
  _raw.emplace(where, Diagnostic{std::move(message), severity});
}

void pepp::tc::DiagnosticTable::add_message(support::SourceLocation where, std::string message, Severity severity,
                                            std::vector<DiagnosticNote> notes) {
  _raw.emplace(where, Diagnostic{std::move(message), severity, std::move(notes)});
}

void pepp::tc::DiagnosticTable::add_message(support::LocationInterval where, std::string message, Severity severity) {
  add_message(support::SourceLocation{{}, where}, std::move(message), severity);
}

void pepp::tc::DiagnosticTable::merge(DiagnosticTable other) { _raw.merge(other._raw); }

size_t pepp::tc::DiagnosticTable::count() const { return _raw.size(); }

size_t pepp::tc::DiagnosticTable::count(Severity minimum) const {
  return std::ranges::count_if(_raw, [minimum](const auto &entry) { return entry.second.severity >= minimum; });
}
