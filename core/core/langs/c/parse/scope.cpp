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

void ScopedSymbolTable::push_scope() {
  _ordinary.push_scope();
  _tags.push_scope();
}

void ScopedSymbolTable::push_hiding_scope() {
  push_scope();
  ++_open_hiding_scopes;
}

void ScopedSymbolTable::pop_scope() {
  _ordinary.pop_scope();
  _tags.pop_scope();
}

void ScopedSymbolTable::pop_hiding_scope() {
  pop_scope();
  if (_open_hiding_scopes) --_open_hiding_scopes;
}

bool ScopedSymbolTable::at_file_scope() const { return _ordinary.depth() - _open_hiding_scopes == 1; }

ScopeDeclarations ScopedSymbolTable::copy_innermost_scope() const {
  const auto &ordinary = _ordinary.innermost_entries();
  const auto &tags = _tags.innermost_entries();
  return {{ordinary.begin(), ordinary.end()}, {tags.begin(), tags.end()}};
}

void ScopedSymbolTable::define(const ScopeDeclarations &declarations) {
  for (const auto &[name, identifier] : declarations.ordinary) define(name, identifier);
  for (const auto &[name, tag] : declarations.tags) define_tag(name, tag);
}

const OrdinaryIdentifier *ScopedSymbolTable::lookup(IdentID name) const { return _ordinary.lookup(name); }

const OrdinaryIdentifier *ScopedSymbolTable::lookup_innermost(IdentID name) const {
  return _ordinary.lookup_innermost(name);
}

void ScopedSymbolTable::define(IdentID name, const OrdinaryIdentifier &identifier) {
  _ordinary.define(name, identifier);
  if (linkage_of(identifier) == Linkage::None) return;
  else if (_external_scope.insert_or_assign(name, identifier).second) _names_with_linkage.push_back(name);
}

const OrdinaryIdentifier *ScopedSymbolTable::lookup_external_scope(IdentID name) const {
  const auto found = _external_scope.find(name);
  return found != _external_scope.end() ? &found->second : nullptr;
}

std::span<const IdentID> ScopedSymbolTable::names_with_linkage() const { return _names_with_linkage; }

void ScopedSymbolTable::record_inline_static(const InlineStatic &candidate) { _inline_statics.push_back(candidate); }

std::span<const InlineStatic> ScopedSymbolTable::inline_statics() const { return _inline_statics; }

const TagDecl *ScopedSymbolTable::lookup_tag(IdentID name) const { return _tags.lookup(name); }

const TagDecl *ScopedSymbolTable::lookup_innermost_tag(IdentID name) const { return _tags.lookup_innermost(name); }

void ScopedSymbolTable::define_tag(IdentID name, const TagDecl &tag) { _tags.define(name, tag); }

void ScopedSymbolTable::set_nodiscard(TypeRef type, const EntityAttribute &nodiscard) {
  _nodiscard_types.try_emplace(type, nodiscard);
}

EntityAttribute ScopedSymbolTable::nodiscard_attribute_of(TypeRef type) const {
  const auto found = _nodiscard_types.find(type);
  return found != _nodiscard_types.end() ? found->second : EntityAttribute{};
}

} // namespace pepp::tc::c
