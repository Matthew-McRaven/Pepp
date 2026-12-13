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
#include "core/ds/alloc/object_arena.hpp"
#include "core/ds/hashed_string_pool.hpp"
#include "core/integers.h"
#include "core/langs/c/data_layout.hpp"
#include "core/langs/c/lex/keywords.hpp"
#include "core/langs/c/source_manager.hpp"
#include "core/langs/c/vfs.hpp"

namespace pepp::tc::c {

enum class CStd : u8 {
  C89,
  C99,
  C11,
  C17,
  C23,
};

// A directory searched for #include files.
struct IncludeDir {
  std::string path;
  // Searched only for #include "...", not #include <...>.
  bool quote_only = false;
};

struct CompileOptions {
  CStd std = CStd::C23;
  bool warnings_as_errors = false;
  bool gnu_keywords = true;
  // Searched in order, so an index into this list identifies a directory.
  std::vector<IncludeDir> include_dirs;
};

// The state and resources of one compilation run.
class CompileContext {
public:
  explicit CompileContext(DataLayout layout, CompileOptions options = {});
  CompileContext(const CompileContext &) = delete;
  CompileContext &operator=(const CompileContext &) = delete;
  CompileContext(CompileContext &&) = delete;
  CompileContext &operator=(CompileContext &&) = delete;

  const DataLayout &layout() const noexcept;
  const CompileOptions &options() const noexcept;
  CompileOptions &options() noexcept;
  // Memory that lives until reset(), such as macro definitions and source text.
  bts::ObjectArena &long_arena() noexcept;
  // Memory for tokens and expansions. Nothing in long_arena() may point into it.
  bts::ObjectArena &short_arena() noexcept;
  support::SourceFileTable &sources() noexcept;
  const support::SourceFileTable &sources() const noexcept;
  VirtualFS &vfs() noexcept;
  const VirtualFS &vfs() const noexcept;
  // Interns each distinct identifier under one ID.
  bts::HashedStringPool &idents() noexcept;
  const bts::HashedStringPool &idents() const noexcept;
  const KeywordTable &keywords() const noexcept;
  SourceManager &locations() noexcept;
  const SourceManager &locations() const noexcept;
  const DiagnosticTable &diagnostics() const noexcept;

  // Record a diagnostic, promoting Warning to Error when warnings_as_errors is enabled.
  void report(support::SourceLocation location, Severity severity, std::string message);
  void report(support::SourceLocation location, Severity severity, std::string message,
              std::vector<DiagnosticNote> notes);

  bool has_errors() const noexcept;
  std::size_t error_count() const noexcept;

  // Return a monotonically increasing value for __COUNTER__ within the current translation unit.
  u32 next_counter() noexcept;

  // Discard per-run allocations, sources, diagnostics, and counters while keeping layout, options, and virtual files.
  // A preprocessor must be rebuilt afterward, because its macros and interned names are gone.
  void reset();
  // Discard the short arena. Every pointer into it dangles afterward.
  void reset_short();

private:
  void seed_identifiers();

  DataLayout _layout;
  CompileOptions _options;
  bts::ObjectArena _long_arena;
  bts::ObjectArena _short_arena;
  support::SourceFileTable _sources;
  VirtualFS _vfs;
  SourceManager _locations;
  bts::HashedStringPool _idents{_long_arena};
  KeywordTable _keywords{_idents};
  DiagnosticTable _diagnostics;
  u32 _counter = 0;
};

} // namespace pepp::tc::c
