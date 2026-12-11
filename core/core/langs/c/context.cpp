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

#include "core/langs/c/context.hpp"

namespace pepp::tc::c {

CompileContext::CompileContext(DataLayout layout, CompileOptions options)
    : _layout(layout), _options(std::move(options)), _strings(std::make_shared<bts::StringPool>()) {}

const DataLayout &CompileContext::layout() const noexcept { return _layout; }
const CompileOptions &CompileContext::options() const noexcept { return _options; }
CompileOptions &CompileContext::options() noexcept { return _options; }
bts::ObjectArena &CompileContext::long_arena() noexcept { return _long_arena; }
bts::ObjectArena &CompileContext::short_arena() noexcept { return _short_arena; }
std::shared_ptr<bts::StringPool> CompileContext::strings() const noexcept { return _strings; }
support::SourceFileTable &CompileContext::sources() noexcept { return _sources; }
const support::SourceFileTable &CompileContext::sources() const noexcept { return _sources; }
VirtualFS &CompileContext::vfs() noexcept { return _vfs; }
const VirtualFS &CompileContext::vfs() const noexcept { return _vfs; }
const DiagnosticTable &CompileContext::diagnostics() const noexcept { return _diagnostics; }

void CompileContext::report(support::SourceLocation location, Severity severity, std::string message) {
  if (severity == Severity::Warning && _options.warnings_as_errors) severity = Severity::Error;
  _diagnostics.add_message(location, std::move(message), severity);
}

void CompileContext::fatal(support::SourceLocation location, std::string message) {
  _diagnostics.add_message(location, message, Severity::Fatal);
  throw CompileAbort(std::move(message));
}

bool CompileContext::has_errors() const noexcept { return error_count() > 0; }

std::size_t CompileContext::error_count() const noexcept { return _diagnostics.count(Severity::Error); }

u32 CompileContext::next_counter() noexcept { return _counter++; }

u32 CompileContext::next_anon_id() noexcept { return _anon_id++; }

void CompileContext::reset_short() { _short_arena.reset(); }

void CompileContext::reset() {
  _long_arena.reset();
  _short_arena.reset();
  _strings = std::make_shared<bts::StringPool>();
  _sources = support::SourceFileTable{};
  _diagnostics = DiagnosticTable{};
  _counter = 0;
  _anon_id = 0;
}

} // namespace pepp::tc::c
