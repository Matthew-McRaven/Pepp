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

#include <optional>
#include <vector>
#include "core/langs/c/ast/translation_unit.hpp"
#include "core/langs/c/lower/lower_error.hpp"
#include "core/langs/c/lower/module_state.hpp"
#include "core/langs/c/lower/types.hpp"

namespace pepp::tc::c {

// Appends the DataDefinition of a file-scope object. Callers must pass a DefinitionKind::Definition.
void lower_data_definition(ModuleState &module_state, const Declaration &declaration);

// Appends a static or thread local object as "<function>.<object>" (e.g., "f.n"), a name no C identifier can equal.
void lower_static_local(ModuleState &module_state, bts::StringID function, const Declaration &declaration);

// An element of an initializer list with a non-constant expression, stored at run time.
struct NonConstantElement {
  // In bytes from the start of the object. For a bit-field, the offset of its first access.
  u64 offset;
  // Never null. Owned by the AST.
  const Expression *value;
  QualifiedType type;
  // Empty unless the element is a bit-field.
  std::vector<BitFieldAccess> bit_field_accesses = {};
};

// The internal data object holding the constant part of an initializer.
struct UnnamedGlobal {
  // Starts with a period (e.g., ".const.1"), so no C identifier matches it.
  bts::StringID symbol;
  // Listed in the order of the initializer list.
  std::vector<NonConstantElement> non_constant_elements;
};

// Defines the data object of an initializer for an automatic object. Each call defines its own object.
UnnamedGlobal create_unnamed_global(ModuleState &module_state, QualifiedType type, const Initializer &initializer,
                                    SourceSite site);

// Returns the symbol of a static or thread compound literal's data object, defining it at the first use. Callers must
// pass a CompoundLiteral expression.
bts::StringID get_or_create_compound_literal_symbol(ModuleState &module_state, const Expression &expression);

// Returns the symbol of the data object holding a string literal, defining it at the first use. Literals with equal
// bytes and alignment share one object (C23 6.4.5p7). The object is constant and internal, and its name (e.g., ".str",
// ".str.1") is not a C identifier.
bts::StringID get_or_create_string_symbol(ModuleState &module_state, const StringLiteral &literal);

} // namespace pepp::tc::c
