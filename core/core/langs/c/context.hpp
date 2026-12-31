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

#include <string>
#include <vector>
#include "core/compile/diagnostic/diagnostic_table.hpp"
#include "core/compile/diagnostic/severity.hpp"
#include "core/compile/source/source_table.hpp"
#include "core/compile/target/subtarget.hpp"
#include "core/ds/alloc/object_arena.hpp"
#include "core/ds/hashed_string_pool.hpp"
#include "core/integers.h"
#include "core/io/in_memory_filesystem_provider.hpp"
#include "core/langs/c/entity_id.hpp"
#include "core/langs/c/lex/keywords.hpp"
#include "core/langs/c/options.hpp"
#include "core/langs/c/source_manager.hpp"

namespace pepp::tc::c {

class BuiltinTypes;
struct Token;
class TypeTable;

// One compilation run. Call reset() to reuse the subtarget, options and virtual files for the next.
class CompileContext {
public:
  explicit CompileContext(Subtarget subtarget, CompileOptions options = {});
  // Uses the base instruction set of the layout's architecture.
  explicit CompileContext(DataLayout layout, CompileOptions options = {});
  CompileContext(const CompileContext &) = delete;
  CompileContext &operator=(const CompileContext &) = delete;
  CompileContext(CompileContext &&) = delete;
  CompileContext &operator=(CompileContext &&) = delete;

  const Subtarget &subtarget() const noexcept;
  const DataLayout &layout() const noexcept;
  // Return the run's canonical types, valid until reset().
  BuiltinTypes &builtin_types();
  TypeTable &types();
  const CompileOptions &options() const noexcept;
  CompileOptions &options() noexcept;
  // Memory that lives until reset(), such as macro definitions and spliced source text.
  bts::ObjectArena &long_arena() noexcept;
  // Memory for tokens and expansions. Nothing in long_arena() may point into it.
  bts::ObjectArena &short_arena() noexcept;
  support::SourceFileTable &sources() noexcept;
  const support::SourceFileTable &sources() const noexcept;
  bts::InMemoryFilesystemProvider &vfs() noexcept;
  const bts::InMemoryFilesystemProvider &vfs() const noexcept;
  // Interns each distinct identifier under one ID.
  bts::HashedStringPool &idents() noexcept;
  const bts::HashedStringPool &idents() const noexcept;
  const KeywordTable &keywords() const noexcept;
  SourceManager &locations() noexcept;
  const SourceManager &locations() const noexcept;
  const DiagnosticTable &diagnostics() const noexcept;

  // warnings_as_errors promotes a Warning to Error unless suppress_warnings is set.
  void report(support::SourceLocation location, Severity severity, std::string message);
  void report(support::SourceLocation location, Severity severity, std::string message,
              std::vector<DiagnosticNote> notes);

  bool has_errors() const noexcept;
  std::size_t error_count() const noexcept;

  // Return a monotonically increasing value for __COUNTER__ within the current translation unit.
  u32 next_counter() noexcept;
  // Return a nonzero ID, unique until reset().
  EntityID next_entity_id() noexcept;

  // Discard per-run allocations, sources, diagnostics, and counters while keeping the subtarget, options, and virtual
  // files. A preprocessor must be rebuilt afterward, because its macros and interned names are gone.
  void reset();
  // Discard the short arena. Every pointer into it dangles afterward.
  void reset_short();

private:
  void seed_identifiers();

  Subtarget _subtarget;
  CompileOptions _options;
  bts::ObjectArena _long_arena;
  // Allocated in _long_arena on first reference.
  BuiltinTypes *_builtin_types = nullptr;
  TypeTable *_types = nullptr;
  bts::ObjectArena _short_arena;
  support::SourceFileTable _sources;
  bts::InMemoryFilesystemProvider _vfs;
  SourceManager _locations;
  bts::HashedStringPool _idents{_long_arena};
  KeywordTable _keywords{_idents};
  DiagnosticTable _diagnostics;
  u32 _counter = 0;
  u32 _entity_count = 0;
};

// Returns the keyword spelled by the token, or nullopt. Pass only expanded tokens, since keywords may be macro names.
std::optional<Keyword> keyword_at(const Token &token, const CompileContext &ctx);

} // namespace pepp::tc::c
