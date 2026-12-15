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

#include <unordered_map>
#include <vector>
#include "core/langs/c/parse/ordinary_identifier.hpp"
#include "core/langs/c/pp_ident.hpp"

namespace pepp::tc::c {

// The ordinary identifiers visible at one point of a translation unit.
// Follow the general API design of the object-code-oriented symbol table.
class ScopedSymbolTable {
public:
  void push_scope();
  // An empty stack ignores the call.
  void pop();

  // Search from the innermost scope outward. Returns null for an undeclared name.
  const OrdinaryIdentifier *lookup(IdentID name) const;
  // Returns the name's declaration in the innermost scope, or null.
  const OrdinaryIdentifier *lookup_innermost(IdentID name) const;
  // Declare a name in the innermost scope, replacing an earlier declaration there. Requires a scope.
  void define(IdentID name, const OrdinaryIdentifier &entity);

private:
  // File scope first, innermost last.
  std::vector<std::unordered_map<IdentID, OrdinaryIdentifier, pepp::handle_hash<IdentID>>> _scopes;
};

} // namespace pepp::tc::c
