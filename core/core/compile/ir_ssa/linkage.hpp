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

#include "core/ds/hashed_string_pool.hpp"
#include "core/integers.h"

namespace pepp::tc::ssa {

// Which object files can refer to the symbol of a function or data definition.
enum class Linkage : u8 {
  // Visible only within the defining object file.
  Internal,
  // Visible to other object files.
  External,
  // External. The linker merges common symbols of the same name into one.
  Common,
  // External. Passes may read this definition, but another object file supplies the symbol.
  AvailableExternally,
};

constexpr bool is_declaration_for_linker(Linkage linkage) noexcept { return linkage == Linkage::AvailableExternally; }

// The section containing a definition.
struct Section {
  // Zero for the default section.
  bts::StringID name;
  // The flags of a .section directive (e.g., "aw").
  bts::StringID flags;
};

} // namespace pepp::tc::ssa
