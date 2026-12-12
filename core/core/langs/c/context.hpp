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

#include <memory>
#include <stdexcept>
#include <string>
#include <vector>
#include "core/compile/diagnostic/diagnostic_table.hpp"
#include "core/compile/diagnostic/severity.hpp"
#include "core/compile/source/source_table.hpp"
#include "core/ds/alloc/object_arena.hpp"
#include "core/ds/string_pool.hpp"
#include "core/integers.h"
#include "core/langs/c/data_layout.hpp"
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
  bool short_enums = false;
  // Searched in order, so an index into this list identifies a directory.
  std::vector<IncludeDir> include_dirs;
};

// The exception thrown when a fatal diagnostic aborts translation.
class CompileAbort : public std::runtime_error {
public:
  using std::runtime_error::runtime_error;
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
  std::shared_ptr<bts::StringPool> strings() const noexcept;
  support::SourceFileTable &sources() noexcept;
  const support::SourceFileTable &sources() const noexcept;
  VirtualFS &vfs() noexcept;
  const VirtualFS &vfs() const noexcept;
  const DiagnosticTable &diagnostics() const noexcept;

  // Record a diagnostic, promoting Warning to Error when warnings_as_errors is enabled.
  void report(support::SourceLocation location, Severity severity, std::string message);
  // Record a Fatal diagnostic and throw CompileAbort.
  [[noreturn]] void fatal(support::SourceLocation location, std::string message);

  bool has_errors() const noexcept;
  std::size_t error_count() const noexcept;

  // Return a monotonically increasing value for __COUNTER__ within the current translation unit.
  u32 next_counter() noexcept;
  // Return a unique ID for synthetic labels and anonymous static objects within the current translation unit.
  u32 next_anon_id() noexcept;

  // Discard per-run allocations, sources, diagnostics, and counters while keeping layout, options, and virtual files.
  void reset();
  // Discard the short arena. Every pointer into it dangles afterward.
  void reset_short();

private:
  DataLayout _layout;
  CompileOptions _options;
  bts::ObjectArena _long_arena;
  bts::ObjectArena _short_arena;
  std::shared_ptr<bts::StringPool> _strings;
  support::SourceFileTable _sources;
  VirtualFS _vfs;
  DiagnosticTable _diagnostics;
  u32 _counter = 0, _anon_id = 0;
};

} // namespace pepp::tc::c
