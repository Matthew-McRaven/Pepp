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
#include <string>
#include <string_view>
#include <type_traits>
#include <variant>
#include "core/integers.h"
#include "core/langs/expr/error.hpp"
#include "core/langs/expr/ir.hpp"
#include "core/langs/expr/value.hpp"
#include "core/math/bitmanip/order.hpp"
#include "core/math/bitmanip/span.hpp"

namespace pepp::core::symbol {
class Entry;
class LeafTable;
} // namespace pepp::core::symbol

namespace pepp::tc {

struct SymbolOffset {
  // The symbol a relocation is performed against, held in the hi bytes of r_info. The symbol table owns the entry.
  const core::symbol::Entry *symbol = nullptr;
  i64 addend = 0; // Constant from `symbol + constant`, added to the addend derived for the symbol by the ELF writer.
};
} // namespace pepp::tc
