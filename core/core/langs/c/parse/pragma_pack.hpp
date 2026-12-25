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

#include <span>
#include <string>
#include <string_view>
#include <vector>
#include "core/integers.h"
#include "core/langs/c/lex/token.hpp"

namespace pepp::tc::c {

class CompileContext;

// The effect of the #pragma pack directives read so far.
struct PackState {
  // The cap on a member's alignment in bytes, or 0 for none.
  u8 maximum_field_alignment = 0;
  // The caps saved by push, newest last.
  std::vector<u8> pushed = {};
};

// A malformed or unusable #pragma pack, reported in GCC's wording. JunkAtEndOfPack still applies the request, and the
// others leave the state unchanged.
enum class PragmaPackWarning : u8 {
  AlignmentNotSmallPowerOfTwo,
  PopWithoutMatchingPush,
  UnknownPackAction,
  MalformedPack,
  MalformedPackPush,
  MalformedPackPop,
  JunkAtEndOfPack,
  MissingLeftParenAfterPack,
};

// Returns the warning's message, with the quoted text for the two warnings that take it.
std::string to_string(PragmaPackWarning warning, std::string_view quoted_text = {});

// Apply a pragma line to the state. The line must start with '#' and 'pragma'. Other pragmas are skipped, and a
// malformed pack warns and leaves the state unchanged.
void apply_pragma(PackState &state, CompileContext &ctx, std::span<const Token> line);

} // namespace pepp::tc::c
