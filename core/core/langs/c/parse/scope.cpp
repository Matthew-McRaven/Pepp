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

#include "core/langs/c/parse/scope.hpp"

namespace pepp::tc::c {

void ScopedSymbolTable::push_scope() { _scopes.emplace_back(); }

void ScopedSymbolTable::pop() {
  if (!_scopes.empty()) _scopes.pop_back();
}

const OrdinaryIdentifier *ScopedSymbolTable::lookup(IdentID name) const {
  for (auto scope = _scopes.rbegin(); scope != _scopes.rend(); ++scope)
    if (const auto found = scope->find(name); found != scope->end()) return &found->second;
  return nullptr;
}

const OrdinaryIdentifier *ScopedSymbolTable::lookup_innermost(IdentID name) const {
  if (_scopes.empty()) return nullptr;
  const auto found = _scopes.back().find(name);
  return found != _scopes.back().end() ? &found->second : nullptr;
}

void ScopedSymbolTable::define(IdentID name, const OrdinaryIdentifier &entity) {
  _scopes.back().insert_or_assign(name, entity);
}

} // namespace pepp::tc::c
