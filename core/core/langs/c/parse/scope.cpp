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
#include "core/langs/c/parse/parser_tokens.hpp"

namespace pepp::tc::c {

void ScopedSymbolTable::push_scope() {
  _ordinary.push_scope();
  _tags.push_scope();
}

void ScopedSymbolTable::pop() {
  _ordinary.pop();
  _tags.pop();
}

const OrdinaryIdentifier *ScopedSymbolTable::lookup(IdentID name) const { return _ordinary.lookup(name); }

const OrdinaryIdentifier *ScopedSymbolTable::lookup_innermost(IdentID name) const {
  return _ordinary.lookup_innermost(name);
}

void ScopedSymbolTable::define(IdentID name, const OrdinaryIdentifier &entity) { _ordinary.define(name, entity); }

const TagDecl *ScopedSymbolTable::lookup_tag(IdentID name) const { return _tags.lookup(name); }

const TagDecl *ScopedSymbolTable::lookup_innermost_tag(IdentID name) const { return _tags.lookup_innermost(name); }

void ScopedSymbolTable::define_tag(IdentID name, const TagDecl &tag) { _tags.define(name, tag); }

std::expected<void, ParseError> declare_identifier(ScopedSymbolTable &symbols, const Token &name,
                                                   const OrdinaryIdentifier &entity, CompileContext &ctx) {
  const auto *previous = symbols.lookup_innermost(name.ident_id());
  const auto declared = previous ? redeclare(*previous, entity, ctx) : entity;
  if (!declared) return std::unexpected(error_at(declared.error(), name, site_of(*previous)));
  symbols.define(name.ident_id(), *declared);
  return {};
}

} // namespace pepp::tc::c
