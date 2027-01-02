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

#include <cstddef>
#include <memory>
#include <optional>
#include <span>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>
#include "core/compile/ir_machine/line/base.hpp"
#include "core/compile/macro/macro_replacement.hpp"
#include "core/compile/macro/macro_table.hpp"
#include "core/compile/source/line_directives.hpp"
#include "core/compile/source/source_table.hpp"
#include "core/compile/symbol/symbol_table.hpp"
#include "core/ds/alloc/object_arena.hpp"
#include "core/integers.h"

namespace pepp::tc {
struct MachineFunction;
} // namespace pepp::tc

namespace pepp::tc::asmb {

// Create one context per assembly.
class Context {
public:
  Context();
  // Null means an empty table.
  explicit Context(std::shared_ptr<MacroTable> macros);
  // Borrow a compiler's file table to share its file IDs. The table must outlive the context.
  explicit Context(support::SourceFileTable &sources);
  Context(const Context &) = delete;
  Context &operator=(const Context &) = delete;
  Context(Context &&) = delete;
  Context &operator=(Context &&) = delete;

  support::SourceFileTable &sources() noexcept;
  const support::SourceFileTable &sources() const noexcept;
  support::LineDirectives &line_directives() noexcept;
  const support::LineDirectives &line_directives() const noexcept;
  // Returns the source file assigned to each .file number.
  std::unordered_map<u32, support::SourceFileID> &files_by_number() noexcept;
  const std::unordered_map<u32, support::SourceFileID> &files_by_number() const noexcept;
  core::symbol::SymbolTable &symbol_table() noexcept;
  const core::symbol::SymbolTable &symbol_table() const noexcept;
  MacroTable &macros() noexcept;
  MacroCounters &macro_counters() noexcept;
  // Returns the allocator for IR lines and attributes. The context frees its memory when destroyed.
  bts::ObjectArena &arena() noexcept;
  // Returns a line that lives until the context is destroyed. Callers must not delete it.
  template <typename Line, typename... Args> Line *make_line(Args &&...args) {
    static_assert(std::is_base_of_v<MachineIR, Line>, "Line must derive from MachineIR");
    static_assert(std::is_trivially_destructible_v<Line>, "Line must be trivially destructible");
    return _arena.make<Line>(std::forward<Args>(args)...);
  }
  // Move the lines from an index onward into a function node, and return it. Throws std::logic_error if the index is
  // past the end.
  MachineFunction *make_function(std::size_t first);
  // Defines and returns the first free `.L<N>` at or after the next local number.
  core::symbol::Entry *local_symbol();

  // Returns the top-level lines in source order.
  std::span<MachineIR *const> lines() const noexcept;
  void append_line(MachineIR *line);

private:
  // Must precede _sources, which may bind to this table.
  std::optional<support::SourceFileTable> _owned_sources;
  support::SourceFileTable &_sources;
  support::LineDirectives _line_directives;
  std::unordered_map<u32, support::SourceFileID> _files_by_number;
  core::symbol::SymbolTable _symtab;
  // Declared before _arena, so the definitions outlive the lines that point to them. A purge frees a definition that a
  // line still points to.
  std::shared_ptr<MacroTable> _macros = std::make_shared<MacroTable>();
  MacroCounters _macro_counters;
  bts::ObjectArena _arena;
  u32 _next_local_number = 0;
  std::vector<MachineIR *> _lines;
};

// Returns true if the symbol has Local binding and a ".L" prefix.
bool is_local_label(const core::symbol::Entry &entry) noexcept;

} // namespace pepp::tc::asmb
