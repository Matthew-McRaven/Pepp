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
#include "core/compile/ir_ssa/ref.hpp"
#include "core/langs/c/lower/function_state.hpp"
#include "core/langs/c/lower/module_state.hpp"
#include "core/langs/c/types/type_info.hpp"

namespace pepp::tc::c {

// Returns the IL type of a complete structure or union, defining it on first use. Returns Unimplemented for an
// incomplete record or one the IL cannot represent. Throws std::logic_error if the IL layout differs from the C layout
// or the verifier rejects the type.
std::expected<ssa::TypeID, Unimplemented> get_or_create_record_type(ModuleState &state, const RecordType &record,
                                                                    SourceSite site);

} // namespace pepp::tc::c
