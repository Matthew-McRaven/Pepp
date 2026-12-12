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

namespace pepp::tc::c {

// Identifiers tested by the preprocessor. IdentTable interns them before the keywords, so a directive name that is also
// a keyword (e.g., if) has the ID given here.
enum class ReservedIdent : u32 {
  Defined,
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

// The spelling of a ReservedIdent.
struct ReservedEntry {
  ReservedIdent ident;
  std::string_view text;
};

// Each ReservedIdent appears once, in any order. IdentTable interns the entries in this order.
inline constexpr std::array<ReservedEntry, static_cast<std::size_t>(ReservedIdent::Count)> reserved_entries = {{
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

// Returns the ID that IdentTable gives a reserved identifier, which is its position in reserved_entries.
constexpr u32 id_of(ReservedIdent ident) noexcept {
  for (u32 i = 0; i < reserved_entries.size(); ++i)
    if (reserved_entries[i].ident == ident) return i;
  return static_cast<u32>(reserved_entries.size());
}

constexpr bool reserved_entries_are_complete() noexcept {
  for (u32 i = 0; i < static_cast<u32>(ReservedIdent::Count); ++i)
    if (id_of(static_cast<ReservedIdent>(i)) == reserved_entries.size()) return false;
  return true;
}
static_assert(reserved_entries_are_complete(), "Every ReservedIdent needs an entry in reserved_entries");

} // namespace pepp::tc::c
