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
#include <optional>
#include "core/compile/source/source_table.hpp"
#include "core/compile/symbol/leaf_table.hpp"
#include "core/ds/alloc/object_arena.hpp"

namespace pepp::tc {

// The state of one assembly.
class AsmbContext {
public:
  AsmbContext();
  // Borrow a compiler's file table to share its file IDs. The table must outlive the context.
  explicit AsmbContext(support::SourceFileTable &sources);
  AsmbContext(const AsmbContext &) = delete;
  AsmbContext &operator=(const AsmbContext &) = delete;
  AsmbContext(AsmbContext &&) = delete;
  AsmbContext &operator=(AsmbContext &&) = delete;

  support::SourceFileTable &sources() noexcept;
  const support::SourceFileTable &sources() const noexcept;
  std::shared_ptr<core::symbol::LeafTable> symbol_table() noexcept;
  std::shared_ptr<const core::symbol::LeafTable> symbol_table() const noexcept;
  // Returns the allocator for IR line attributes. Its memory is freed with the context.
  bts::ObjectArena &arena() noexcept;
  // Defines and returns the first free `.L<N>` at or after the next local number.
  core::symbol::Entry *local_symbol();

private:
  // Must precede _sources, which may bind to this table.
  std::optional<support::SourceFileTable> _owned_sources;
  support::SourceFileTable &_sources;
  std::shared_ptr<core::symbol::LeafTable> _symtab = std::make_shared<core::symbol::LeafTable>(2);
  bts::ObjectArena _arena;
  u32 _next_local_number = 0;
};

} // namespace pepp::tc
