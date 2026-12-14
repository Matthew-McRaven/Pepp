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

#include "core/compile/symbol/search_path.hpp"

pepp::core::symbol::SearchPath::SearchPath(u16 pointer_size, std::shared_ptr<bts::PackedStringPool> pool)
    : _pointer_size(pointer_size), _pool(std::move(pool)) {}

void pepp::core::symbol::SearchPath::push(std::shared_ptr<LeafTable> table) { _tables.push_back(std::move(table)); }

void pepp::core::symbol::SearchPath::pop() {
  if (!_tables.empty()) _tables.pop_back();
}

pepp::core::symbol::LeafTable::entry_ptr_t pepp::core::symbol::SearchPath::define(std::string_view name) {
  return innermost().define(name);
}

std::optional<pepp::core::symbol::LeafTable::entry_ptr_t>
pepp::core::symbol::SearchPath::lookup_innermost(std::string_view name) const noexcept {
  return _tables.empty() ? std::nullopt : _tables.back()->get(name);
}

std::optional<pepp::core::symbol::LeafTable::entry_ptr_t>
pepp::core::symbol::SearchPath::lookup(std::string_view name) const noexcept {
  for (auto it = _tables.rbegin(); it != _tables.rend(); ++it)
    if (auto found = (*it)->get(name)) return found;
  return std::nullopt;
}

pepp::core::symbol::LeafTable &pepp::core::symbol::SearchPath::innermost() const { return *_tables.back(); }

pepp::core::symbol::LeafTable &pepp::core::symbol::SearchPath::push_scope() {
  _tables.push_back(std::make_shared<LeafTable>(_pointer_size, _pool));
  return *_tables.back();
}