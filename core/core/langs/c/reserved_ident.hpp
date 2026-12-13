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

#include <array>
#include <cstddef>
#include <string_view>
#include "core/integers.h"
#include "core/langs/c/ident_table.hpp"

namespace pepp::tc::c {

// Identifiers significant to the preprocessor. Inserted before keywords so that they have stable IDs, because the set
// of keywords change across C standards.
enum class ReservedIdent : u32 {
  Defined = 1,
  VaArgs,
  VaOpt,
  PragmaOperator,
  Include,
  IncludeNext,
  Define,
  Undef,
  If,
  Ifdef,
  Ifndef,
  Elif,
  Elifdef,
  Elifndef,
  Else,
  Endif,
  Line,
  Error,
  Warning,
  Pragma,
  Once,
  Count,
};

struct ReservedEntry {
  ReservedIdent ident;
  std::string_view text;
};

// Ordered by ReservedIdent. Position 0 stores ID 1.
inline constexpr std::array<ReservedEntry, static_cast<std::size_t>(ReservedIdent::Count) - 1> reserved_entries = {{
    {ReservedIdent::Defined, "defined"},
    {ReservedIdent::VaArgs, "__VA_ARGS__"},
    {ReservedIdent::VaOpt, "__VA_OPT__"},
    {ReservedIdent::PragmaOperator, "_Pragma"},
    {ReservedIdent::Include, "include"},
    {ReservedIdent::IncludeNext, "include_next"},
    {ReservedIdent::Define, "define"},
    {ReservedIdent::Undef, "undef"},
    {ReservedIdent::If, "if"},
    {ReservedIdent::Ifdef, "ifdef"},
    {ReservedIdent::Ifndef, "ifndef"},
    {ReservedIdent::Elif, "elif"},
    {ReservedIdent::Elifdef, "elifdef"},
    {ReservedIdent::Elifndef, "elifndef"},
    {ReservedIdent::Else, "else"},
    {ReservedIdent::Endif, "endif"},
    {ReservedIdent::Line, "line"},
    {ReservedIdent::Error, "error"},
    {ReservedIdent::Warning, "warning"},
    {ReservedIdent::Pragma, "pragma"},
    {ReservedIdent::Once, "once"},
}};

constexpr IdentID id_of(ReservedIdent ident) noexcept { return IdentID{static_cast<u32>(ident)}; }

constexpr bool reserved_entries_are_ordered() noexcept {
  for (u32 i = 0; i < reserved_entries.size(); ++i)
    if (id_of(reserved_entries[i].ident).value != i + 1) return false;
  return true;
}
static_assert(reserved_entries_are_ordered(), "reserved_entries must list each ReservedIdent in enum order");

} // namespace pepp::tc::c
