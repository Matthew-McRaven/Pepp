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
#include <string>
#include <type_traits>
#include <utility>
#include <vector>
#include "core/compile/ir_machine/attr_section.hpp"
#include "core/compile/ir_machine/line_base.hpp"
#include "core/compile/macro/macro_registry.hpp"
#include "core/compile/source/line_table.hpp"
#include "core/compile/source/source_table.hpp"
#include "core/compile/symbol/leaf_table.hpp"
#include "core/ds/alloc/object_arena.hpp"
#include "core/integers.h"
#include "core/langs/asmb/ir_program.hpp"

namespace pepp::tc {

struct MachineFunction;

struct SectionDescriptor {
  std::string name;
  SectionFlags flags;
  u16 alignment = 1;
  // The section's size. A Z section writes none of these bytes to the ELF file.
  u32 byte_count = 0;
  // ELF section index of the first output section, after the null entry and .shstrtab.
  static constexpr u16 section_base_index = 2;
  u16 section_index = section_base_index;
};

inline const SectionDescriptor default_descriptor = {.name = ".text", .flags = SectionFlags(true, true, true, false)};

// Create one context per assembly.
class AsmbContext {
public:
  AsmbContext();
  // Null means an empty registry.
  explicit AsmbContext(std::shared_ptr<MacroRegistry> macros);
  // Borrow a compiler's file table to share its file IDs. The table must outlive the context.
  explicit AsmbContext(support::SourceFileTable &sources);
  AsmbContext(const AsmbContext &) = delete;
  AsmbContext &operator=(const AsmbContext &) = delete;
  AsmbContext(AsmbContext &&) = delete;
  AsmbContext &operator=(AsmbContext &&) = delete;

  support::SourceFileTable &sources() noexcept;
  const support::SourceFileTable &sources() const noexcept;
  support::LineTable &line_directives() noexcept;
  const support::LineTable &line_directives() const noexcept;
  std::shared_ptr<core::symbol::LeafTable> symbol_table() noexcept;
  std::shared_ptr<const core::symbol::LeafTable> symbol_table() const noexcept;
  std::shared_ptr<MacroRegistry> macros() noexcept;
  // Returns the allocator for IR lines and attributes. The context frees its memory when destroyed.
  bts::ObjectArena &arena() noexcept;
  // Returns a line that lives until the context is destroyed. Callers must not delete it.
  template <typename Line, typename... Args> Line *make_line(Args &&...args) {
    static_assert(std::is_base_of_v<MachineIR, Line>, "Line must derive from MachineIR");
    static_assert(std::is_trivially_destructible_v<Line>, "Line must be trivially destructible");
    return _arena.make<Line>(std::forward<Args>(args)...);
  }
  // Move the lines from an index onward into a function node, and return it. Throws std::logic_error if the index is
  // past the end. Callers must not release() a mark taken between appending the line at that index and this call, since
  // doing so frees the node.
  MachineFunction *make_function(std::size_t first);
  // Defines and returns the first free `.L<N>` at or after the next local number.
  core::symbol::Entry *local_symbol();

  // Returns the top-level lines in source order.
  std::span<MachineIR *const> lines() const noexcept;
  void append_line(MachineIR *line);

  // The line count and arena position restored by release().
  struct Mark {
    bts::ObjectArena::Mark arena;
    std::size_t line_count;
  };
  Mark mark() const noexcept;
  // Remove the lines and arena objects added after the mark. Throws std::logic_error if an earlier release() or arena
  // reset freed the marked position.
  void release(const Mark &mark);

private:
  // Must precede _sources, which may bind to this table.
  std::optional<support::SourceFileTable> _owned_sources;
  support::SourceFileTable &_sources;
  support::LineTable _line_directives;
  std::shared_ptr<core::symbol::LeafTable> _symtab = std::make_shared<core::symbol::LeafTable>(2);
  // Declared before _arena, so the definitions outlive the lines that point to them. A purge frees a definition that a
  // line still points to.
  std::shared_ptr<MacroRegistry> _macros = std::make_shared<MacroRegistry>();
  bts::ObjectArena _arena;
  u32 _next_local_number = 0;
  IRProgram _lines;
};

// Returns true if the symbol has Local binding and a ".L" prefix.
bool is_local_label(const core::symbol::Entry &entry) noexcept;

} // namespace pepp::tc
