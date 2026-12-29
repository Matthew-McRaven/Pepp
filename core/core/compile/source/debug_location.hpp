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

#include "core/compile/source/source_table.hpp"
#include "core/ds/opaque_handle.hpp"
#include "core/integers.h"

namespace pepp::tc::support {

// A function or lexical block, numbered by the front end's debugging information. The default is an unknown scope.
using DebugScopeID = bts::OpaqueHandle<struct DebugScopeTag, u32>;

// The origin of an instruction in the source.
struct DebugLocation {
  DebugLocation() = default;
  // Implicit, since most callers have only a source location.
  DebugLocation(const SourceLocation &source, DebugScopeID scope = {}) : source(source), scope(scope) {}
  auto operator<=>(const DebugLocation &) const = default;
  bool operator==(const DebugLocation &) const = default;

  SourceLocation source;
  DebugScopeID scope;
};

} // namespace pepp::tc::support
