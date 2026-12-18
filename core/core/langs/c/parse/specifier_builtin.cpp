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
 *
 * Portions of this file are derived from slimcc under the MIT License.
 *
 * Copyright (c) 2019 Rui Ueyama
 * Copyright (c) 2023-2026 Hsiang-Ying Fu
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */

#include <algorithm>
#include <optional>
#include "core/langs/c/lex/token_enum.hpp"
#include "core/langs/c/options.hpp"
#include "core/langs/c/parse/specifier_builtin.hpp"
#include "core/langs/c/types/builtin.hpp"
#include "core/macros.hpp"

namespace pepp::tc::c {

namespace {

enum TypeSpecifier : u16 {
  NoSpecifier = 0,
  VoidSpecifier = 1 << 0,
  BoolSpecifier = 1 << 1,
  CharSpecifier = 1 << 2,
  ShortSpecifier = 1 << 3,
  IntSpecifier = 1 << 4,
  LongSpecifier = 1 << 5,
  SecondLongSpecifier = 1 << 6,
  SignedSpecifier = 1 << 7,
  UnsignedSpecifier = 1 << 8,
  FloatSpecifier = 1 << 9,
  DoubleSpecifier = 1 << 10,
  BitIntSpecifier = 1 << 11,
};

struct TypeSpecifierCombination {
  u16 required;
  u16 allowed;
  // Unset for _BitInt, which has no built-in kind.
  std::optional<BuiltinKind> kind;
};

// The multisets of type specifiers permitted by C23 6.7.2p2, each in any order.
constexpr TypeSpecifierCombination type_specifier_combinations[] = {
    {VoidSpecifier, VoidSpecifier, BuiltinKind::Void},
    {BoolSpecifier, BoolSpecifier, BuiltinKind::Bool},
    {CharSpecifier, CharSpecifier, BuiltinKind::Char},
    {CharSpecifier | SignedSpecifier, CharSpecifier | SignedSpecifier, BuiltinKind::SChar},
    {CharSpecifier | UnsignedSpecifier, CharSpecifier | UnsignedSpecifier, BuiltinKind::UChar},
    {ShortSpecifier, ShortSpecifier | SignedSpecifier | IntSpecifier, BuiltinKind::Short},
    {ShortSpecifier | UnsignedSpecifier, ShortSpecifier | UnsignedSpecifier | IntSpecifier, BuiltinKind::UShort},
    {NoSpecifier, SignedSpecifier | IntSpecifier, BuiltinKind::Int},
    {UnsignedSpecifier, UnsignedSpecifier | IntSpecifier, BuiltinKind::UInt},
    {LongSpecifier, LongSpecifier | SignedSpecifier | IntSpecifier, BuiltinKind::Long},
    {LongSpecifier | UnsignedSpecifier, LongSpecifier | UnsignedSpecifier | IntSpecifier, BuiltinKind::ULong},
    {LongSpecifier | SecondLongSpecifier, LongSpecifier | SecondLongSpecifier | SignedSpecifier | IntSpecifier,
     BuiltinKind::LLong},
    {LongSpecifier | SecondLongSpecifier | UnsignedSpecifier,
     LongSpecifier | SecondLongSpecifier | UnsignedSpecifier | IntSpecifier, BuiltinKind::ULLong},
    {BitIntSpecifier, BitIntSpecifier | SignedSpecifier, std::nullopt},
    {BitIntSpecifier | UnsignedSpecifier, BitIntSpecifier | UnsignedSpecifier, std::nullopt},
    {FloatSpecifier, FloatSpecifier, BuiltinKind::Float},
    {DoubleSpecifier, DoubleSpecifier, BuiltinKind::Double},
    {LongSpecifier | DoubleSpecifier, LongSpecifier | DoubleSpecifier, BuiltinKind::LongDouble},
};

// Returns the mask bit of a type specifier, or NoSpecifier for other keywords.
TypeSpecifier type_specifier(Keyword keyword) {
  switch (keyword) {
  case Keyword::Void: return VoidSpecifier;
  case Keyword::Bool: return BoolSpecifier;
  case Keyword::Char: return CharSpecifier;
  case Keyword::Short: return ShortSpecifier;
  case Keyword::Int: return IntSpecifier;
  case Keyword::Long: return LongSpecifier;
  case Keyword::Signed: return SignedSpecifier;
  case Keyword::Unsigned: return UnsignedSpecifier;
  case Keyword::Float: return FloatSpecifier;
  case Keyword::Double: return DoubleSpecifier;
  case Keyword::BitInt: return BitIntSpecifier;
  default: return NoSpecifier;
  }
}

} // namespace

bool is_builtin_type_specifier(Keyword keyword) { return type_specifier(keyword) != NoSpecifier; }

std::expected<void, ParseErrorCode> BuiltinTypeSpecifiers::add(Keyword keyword, CStd standard) {
  auto specifier = type_specifier(keyword);
  if (specifier == LongSpecifier && (_specifier_mask & LongSpecifier)) specifier = SecondLongSpecifier;
  if (specifier == NoSpecifier || (_specifier_mask & specifier))
    return std::unexpected(ParseErrorCode::ConflictingTypes);

  const auto combined = static_cast<u16>(_specifier_mask | specifier);
  const auto allows_specifiers = [combined](const TypeSpecifierCombination &combination) {
    return (combined & combination.allowed) == combined;
  };
  if (!std::ranges::any_of(type_specifier_combinations, allows_specifiers))
    return std::unexpected(ParseErrorCode::ConflictingTypes);
  else if (specifier == SecondLongSpecifier && standard == CStd::C89)
    return std::unexpected(ParseErrorCode::LongLongRequiresC99);
  else if (specifier == BitIntSpecifier && standard < CStd::C23)
    return std::unexpected(ParseErrorCode::BitIntRequiresC23);
  _specifier_mask = combined;
  return {};
}

bool BuiltinTypeSpecifiers::empty() const noexcept { return _specifier_mask == NoSpecifier; }

BuiltinKind BuiltinTypeSpecifiers::kind() const {
  for (const auto &combination : type_specifier_combinations)
    if ((_specifier_mask & combination.required) == combination.required &&
        (_specifier_mask & combination.allowed) == _specifier_mask)
      return *combination.kind;
  PEPP_UNREACHABLE();
}

bool BuiltinTypeSpecifiers::is_bit_int() const noexcept { return _specifier_mask & BitIntSpecifier; }

bool BuiltinTypeSpecifiers::is_unsigned() const noexcept { return _specifier_mask & UnsignedSpecifier; }

} // namespace pepp::tc::c
