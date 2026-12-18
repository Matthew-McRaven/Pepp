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

#include <expected>
#include <vector>
#include "core/langs/c/ast/translation_unit.hpp"
#include "core/langs/c/lower/function_state.hpp"
#include "core/langs/c/lower/module_state.hpp"

namespace pepp::tc::c {

// Appends the DataDefinition of a file-scope object definition to the module. Returns Unimplemented for a construct not
// lowered yet. Callers must pass a Declaration with DefinitionKind::Definition. Subobjects without an initializer and
// padding are zeros (C23 6.7.10p20), and so is an object without an initializer (C23 6.7.10p11, 6.9.2p2).
std::expected<void, Unimplemented> lower_data_definition(ModuleState &module_state, const Declaration &declaration);

// Appends a static or thread local object as "<function>.<object>" (e.g., "f.n"), a name no C identifier can equal.
// Returns Unimplemented for a construct not lowered yet, as lower_data_definition does.
std::expected<void, Unimplemented> lower_static_local(ModuleState &module_state, bts::StringID function,
                                                      const Declaration &declaration);

// An element of an initializer list with a non-constant expression, stored at run time.
struct NonConstantElement {
  // In bytes from the start of the object.
  u64 offset;
  // Never null. Owned by the AST.
  const Expression *value;
  QualifiedType type;
};

// The internal data object holding the constant part of an initializer.
struct InitializerImage {
  // Starts with a period (e.g., ".const.4"), so no C identifier matches it.
  bts::StringID symbol;
  // Listed in the order of the initializer list.
  std::vector<NonConstantElement> non_constant_elements;
};

// Defines the data object of an initializer for an automatic object, after createUnnamedGlobalForMemcpyFrom in Clang.
// Each call defines its own object. Returns Unimplemented for a construct rejected by a file-scope initializer (e.g.,
// a floating element), and for a non-constant element of a type with no value class.
std::expected<InitializerImage, Unimplemented> create_initializer_image(ModuleState &module_state, QualifiedType type,
                                                                        const Initializer &initializer,
                                                                        SourceSite site);

// Returns the symbol of the data object of a compound literal of static or thread storage duration, defining it at the
// first use. The name (e.g., ".compoundliteral.2") is not a C identifier. Callers must pass a CompoundLiteral
// expression. Returns Unimplemented for a construct rejected by a file-scope initializer.
std::expected<bts::StringID, Unimplemented> get_or_create_compound_literal_symbol(ModuleState &module_state,
                                                                                  const Expression &expression);

// Returns the symbol of the data object holding a string literal, defining it at the first use. Literals with equal
// bytes and alignment share one object (C23 6.4.5p7). The object is constant and internal, and its name (e.g., ".str",
// ".str.1") is not a C identifier.
bts::StringID get_or_create_string_symbol(ModuleState &module_state, const StringLiteral &literal);

} // namespace pepp::tc::c
