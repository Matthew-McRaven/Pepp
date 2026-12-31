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

#include <stdexcept>
#include <unordered_map>
#include <vector>
#include "core/ds/opaque_handle.hpp"

namespace pepp::bts {

// A map in which inner scopes shadow outer ones.
template <class Key, class Value, class Hash = handle_hash<Key>> class ScopedMap {
public:
  void push_scope() { _scopes.emplace_back(); }
  std::size_t depth() const { return _scopes.size(); }
  void pop_scope() {
    check_open();
    _scopes.pop_back();
  }

  // Returns the key's value from the nearest scope that defines it, or null.
  const Value *lookup(const Key &key) const {
    for (auto scope = _scopes.rbegin(); scope != _scopes.rend(); ++scope)
      if (const auto found = scope->find(key); found != scope->end()) return &found->second;
    return nullptr;
  }
  // Returns the key's value in the innermost scope, or null.
  const Value *lookup_innermost(const Key &key) const {
    if (_scopes.empty()) return nullptr;
    const auto found = _scopes.back().find(key);
    return found != _scopes.back().end() ? &found->second : nullptr;
  }
  const std::unordered_map<Key, Value, Hash> &innermost_entries() const {
    check_open();
    return _scopes.back();
  }
  // Replaces an earlier value for the key in the innermost scope.
  void define(const Key &key, const Value &value) {
    check_open();
    _scopes.back().insert_or_assign(key, value);
  }

private:
  void check_open() const {
    if (_scopes.empty()) throw std::logic_error("ScopedMap: no scope is open");
  }

  // Outermost first.
  std::vector<std::unordered_map<Key, Value, Hash>> _scopes;
};

} // namespace pepp::bts
