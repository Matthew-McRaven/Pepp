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
#include "core/langs/c/ast/translation_unit.hpp"
#include "core/langs/c/lower/function_state.hpp"
#include "core/langs/c/lower/module_state.hpp"

namespace pepp::tc::c {

// Appends the DataDefinition of a file-scope object definition to the module. Returns Unimplemented for a construct not
// lowered yet. Callers must pass a Declaration with DefinitionKind::Definition. Subobjects without an initializer and
// padding are zeros (C23 6.7.10p20), and so is an object without an initializer (C23 6.7.10p11, 6.9.2p2).
std::expected<void, Unimplemented> lower_data_definition(ModuleState &module_state, const Declaration &declaration);

// Returns the symbol of the data object holding a string literal, defining it at the first use. Literals with equal
// bytes and alignment share one object (C23 6.4.5p7). The object is constant and internal, and its name (e.g., ".str",
// ".str.1") is not a C identifier.
bts::StringID get_or_create_string_symbol(ModuleState &module_state, const StringLiteral &literal);

} // namespace pepp::tc::c
