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
#include "core/ds/hashed_string_pool.hpp"
#include "core/integers.h"

namespace pepp::tc::c {

using IdentID = bts::StringID;

// A preprocessor identifier with a stable ID across C dialects.
enum class PPIdent : u32 {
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
  Pack,
  Push,
  Pop,
  Embed,
  Count,
};

struct PPIdentEntry {
  PPIdent ident;
  std::string_view text;
};

// ID 0 is unused. Index by ID minus one.
inline constexpr std::array<PPIdentEntry, static_cast<std::size_t>(PPIdent::Count) - 1> pp_idents = {{
    {PPIdent::Defined, "defined"},
    {PPIdent::VaArgs, "__VA_ARGS__"},
    {PPIdent::VaOpt, "__VA_OPT__"},
    {PPIdent::PragmaOperator, "_Pragma"},
    {PPIdent::Include, "include"},
    {PPIdent::IncludeNext, "include_next"},
    {PPIdent::Define, "define"},
    {PPIdent::Undef, "undef"},
    {PPIdent::If, "if"},
    {PPIdent::Ifdef, "ifdef"},
    {PPIdent::Ifndef, "ifndef"},
    {PPIdent::Elif, "elif"},
    {PPIdent::Elifdef, "elifdef"},
    {PPIdent::Elifndef, "elifndef"},
    {PPIdent::Else, "else"},
    {PPIdent::Endif, "endif"},
    {PPIdent::Line, "line"},
    {PPIdent::Error, "error"},
    {PPIdent::Warning, "warning"},
    {PPIdent::Pragma, "pragma"},
    {PPIdent::Once, "once"},
    {PPIdent::Pack, "pack"},
    {PPIdent::Push, "push"},
    {PPIdent::Pop, "pop"},
    {PPIdent::Embed, "embed"},
}};

constexpr IdentID id_of(PPIdent ident) noexcept { return IdentID{static_cast<u32>(ident)}; }

constexpr bool pp_idents_are_ordered() noexcept {
  for (u32 i = 0; i < pp_idents.size(); ++i)
    if (id_of(pp_idents[i].ident).value != i + 1) return false;
  return true;
}
static_assert(pp_idents_are_ordered(), "pp_idents must list each PPIdent in enum order");

} // namespace pepp::tc::c
