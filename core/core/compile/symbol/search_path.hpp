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
#include <string_view>
#include <vector>
#include "core/compile/symbol/leaf_table.hpp"

namespace pepp::core::symbol {
// Form a linked-list of symbol tables to represent lexical scopes.
// Not applicable to languages which have more than one scope hierarchy (e.g., class scopes in C++)
class SearchPath {
public:
  // Tables created automatically by push_scope will use the pool automatically.
  SearchPath(u16 pointer_size, std::shared_ptr<bts::PackedStringPool> pool);

  // Push an existing table as the new innermost scope.
  void push(std::shared_ptr<LeafTable> table);
  LeafTable &push_scope();

  void pop();
  std::size_t depth() const { return _tables.size(); }
  bool empty() const { return _tables.empty(); }
  // Requires a non-empty path.
  LeafTable &innermost() const;

  // Search all tables from nearest to more distance scope
  std::optional<LeafTable::entry_ptr_t> lookup(std::string_view name) const noexcept;
  // Check only the innermost table (e.g., to detect redeclaration).
  std::optional<LeafTable::entry_ptr_t> lookup_innermost(std::string_view name) const noexcept;

  // Insert a definition in the nearest scope.
  LeafTable::entry_ptr_t define(std::string_view name);

private:
  u16 _pointer_size;
  std::shared_ptr<bts::PackedStringPool> _pool;
  std::vector<std::shared_ptr<LeafTable>> _tables;
};
} // namespace pepp::core::symbol
