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
#include "core/langs/c/lex/token.hpp"
#include "core/langs/c/pp_ident.hpp"
#include "core/langs/c/types/builtin.hpp"
#include "core/langs/c/types/type_table.hpp"

namespace pepp::tc::c {

CompileContext::CompileContext(Subtarget subtarget, CompileOptions options)
    : _subtarget(subtarget), _options(std::move(options)) {
  seed_identifiers();
}

CompileContext::CompileContext(DataLayout layout, CompileOptions options)
    : CompileContext(Subtarget{.layout = layout}, std::move(options)) {}

const Subtarget &CompileContext::subtarget() const noexcept { return _subtarget; }
const DataLayout &CompileContext::layout() const noexcept { return _subtarget.layout; }

BuiltinTypes &CompileContext::builtin_types() {
  if (!_builtin_types) _builtin_types = _long_arena.make<BuiltinTypes>(_subtarget.layout, _long_arena);
  return *_builtin_types;
}

TypeTable &CompileContext::types() {
  if (!_types) _types = _long_arena.make<TypeTable>(_subtarget.layout, _options, _long_arena);
  return *_types;
}

const CompileOptions &CompileContext::options() const noexcept { return _options; }
CompileOptions &CompileContext::options() noexcept { return _options; }
bts::ObjectArena &CompileContext::long_arena() noexcept { return _long_arena; }
bts::ObjectArena &CompileContext::short_arena() noexcept { return _short_arena; }
support::SourceFileTable &CompileContext::sources() noexcept { return _sources; }
const support::SourceFileTable &CompileContext::sources() const noexcept { return _sources; }
bts::HashedStringPool &CompileContext::idents() noexcept { return _idents; }
const bts::HashedStringPool &CompileContext::idents() const noexcept { return _idents; }
const KeywordTable &CompileContext::keywords() const noexcept { return _keywords; }
SourceManager &CompileContext::locations() noexcept { return _locations; }
const SourceManager &CompileContext::locations() const noexcept { return _locations; }
bts::InMemoryFilesystemProvider &CompileContext::vfs() noexcept { return _vfs; }
const bts::InMemoryFilesystemProvider &CompileContext::vfs() const noexcept { return _vfs; }
const DiagnosticTable &CompileContext::diagnostics() const noexcept { return _diagnostics; }

void CompileContext::report(support::SourceLocation location, Severity severity, std::string message) {
  report(location, severity, std::move(message), {});
}

void CompileContext::report(support::SourceLocation location, Severity severity, std::string message,
                            std::vector<DiagnosticNote> notes) {
  if (severity == Severity::Warning && _options.warnings_as_errors && !_options.suppress_warnings)
    severity = Severity::Error;
  _diagnostics.add_message(location, std::move(message), severity, std::move(notes));
}

bool CompileContext::has_errors() const noexcept { return error_count() > 0; }

std::size_t CompileContext::error_count() const noexcept { return _diagnostics.count(Severity::Error); }

u32 CompileContext::next_counter() noexcept { return _counter++; }

EntityID CompileContext::next_entity_id() noexcept { return EntityID{++_entity_count}; }

void CompileContext::reset_short() { _short_arena.reset(); }

void CompileContext::reset() {
  _builtin_types = nullptr;
  _types = nullptr;
  _long_arena.reset();
  _short_arena.reset();
  _sources = support::SourceFileTable{};
  _locations.clear();
  _idents.reset();
  seed_identifiers();
  _diagnostics = DiagnosticTable{};
  _counter = 0;
  _entity_count = 0;
}

void CompileContext::seed_identifiers() {
  for (const auto &entry : pp_idents) _idents.intern(entry.text);
  _keywords.seed_identifiers();
}

std::optional<Keyword> keyword_at(const Token &token, const CompileContext &ctx) {
  if (token.category != lex::TokenCategory::Identifier) return std::nullopt;
  else return ctx.keywords().classify(token.ident_id(), ctx.options());
}

} // namespace pepp::tc::c
