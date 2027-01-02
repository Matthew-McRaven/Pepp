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

#include "core/compile/ir_machine/attr/base.hpp"
#include "core/compile/source/debug_location.hpp"

namespace pepp::tc {
// The function or lexical block containing a machine line. A line of unknown scope has none.
struct DebugScope : public AAttribute {
  static constexpr int TYPE = static_cast<int>(Type::DebugScope);
  int type() const override;
  explicit DebugScope(support::DebugScopeID id);
  support::DebugScopeID id;
};
} // namespace pepp::tc
