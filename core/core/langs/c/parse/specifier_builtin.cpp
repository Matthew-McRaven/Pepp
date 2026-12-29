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

#include "core/langs/c/parse/specifier_builtin.hpp"
#include <algorithm>
#include <optional>
#include "core/langs/c/lex/token_enum.hpp"
#include "core/langs/c/options.hpp"
#include "core/langs/c/types/builtin.hpp"
#include "core/macros.hpp"
#include "core/math/bitmanip/enums.hpp"

namespace pepp::tc::c {

enum class TypeSpecifier : u16 {
  None = 0,
  Void = 1 << 0,
  Bool = 1 << 1,
  Char = 1 << 2,
  Short = 1 << 3,
  Int = 1 << 4,
  Long = 1 << 5,
  SecondLong = 1 << 6,
  Signed = 1 << 7,
  Unsigned = 1 << 8,
  Float = 1 << 9,
  Double = 1 << 10,
  BitInt = 1 << 11,
};
consteval void is_bitflags(TypeSpecifier);

namespace {

using namespace bits;
using enum TypeSpecifier;

struct TypeSpecifierCombination {
  TypeSpecifier required;
  TypeSpecifier allowed;
  // Unset for _BitInt, which has no built-in kind.
  std::optional<BuiltinKind> kind;
};

// The multisets of type specifiers permitted by C23 6.7.2p2, each in any order.
constexpr TypeSpecifierCombination type_specifier_combinations[] = {
    {Void, Void, BuiltinKind::Void},
    {Bool, Bool, BuiltinKind::Bool},
    {Char, Char, BuiltinKind::Char},
    {Char | Signed, Char | Signed, BuiltinKind::SChar},
    {Char | Unsigned, Char | Unsigned, BuiltinKind::UChar},
    {Short, Short | Signed | Int, BuiltinKind::Short},
    {Short | Unsigned, Short | Unsigned | Int, BuiltinKind::UShort},
    {None, Signed | Int, BuiltinKind::Int},
    {Unsigned, Unsigned | Int, BuiltinKind::UInt},
    {Long, Long | Signed | Int, BuiltinKind::Long},
    {Long | Unsigned, Long | Unsigned | Int, BuiltinKind::ULong},
    {Long | SecondLong, Long | SecondLong | Signed | Int, BuiltinKind::LLong},
    {Long | SecondLong | Unsigned, Long | SecondLong | Unsigned | Int, BuiltinKind::ULLong},
    {BitInt, BitInt | Signed, std::nullopt},
    {BitInt | Unsigned, BitInt | Unsigned, std::nullopt},
    {Float, Float, BuiltinKind::Float},
    {Double, Double, BuiltinKind::Double},
    {Long | Double, Long | Double, BuiltinKind::LongDouble},
};

// Returns the flag of a type specifier, or None for other keywords.
TypeSpecifier type_specifier(Keyword keyword) {
  switch (keyword) {
  case Keyword::Void: return Void;
  case Keyword::Bool: return Bool;
  case Keyword::Char: return Char;
  case Keyword::Short: return Short;
  case Keyword::Int: return Int;
  case Keyword::Long: return Long;
  case Keyword::Signed: return Signed;
  case Keyword::Unsigned: return Unsigned;
  case Keyword::Float: return Float;
  case Keyword::Double: return Double;
  case Keyword::BitInt: return BitInt;
  default: return None;
  }
}

} // namespace

bool is_builtin_type_specifier(Keyword keyword) { return type_specifier(keyword) != None; }

std::expected<void, ParseErrorCode> BuiltinTypeSpecifiers::add(Keyword keyword, LangStandard standard) {
  auto specifier = type_specifier(keyword);
  if (specifier == Long && any(_specifiers & Long)) specifier = SecondLong;
  if (specifier == None || any(_specifiers & specifier)) return std::unexpected(ParseErrorCode::ConflictingTypes);

  const auto combined = _specifiers | specifier;
  const auto allows_specifiers = [combined](const TypeSpecifierCombination &combination) {
    return (combined & combination.allowed) == combined;
  };
  if (!std::ranges::any_of(type_specifier_combinations, allows_specifiers))
    return std::unexpected(ParseErrorCode::ConflictingTypes);
  else if (specifier == SecondLong && standard == LangStandard::C89)
    return std::unexpected(ParseErrorCode::LongLongRequiresC99);
  else if (specifier == BitInt && standard < LangStandard::C23)
    return std::unexpected(ParseErrorCode::BitIntRequiresC23);
  _specifiers = combined;
  return {};
}

bool BuiltinTypeSpecifiers::empty() const noexcept { return _specifiers == None; }

BuiltinKind BuiltinTypeSpecifiers::kind() const {
  for (const auto &combination : type_specifier_combinations)
    if ((_specifiers & combination.required) == combination.required &&
        (_specifiers & combination.allowed) == _specifiers)
      return *combination.kind;
  PEPP_UNREACHABLE();
}

bool BuiltinTypeSpecifiers::is_bit_int() const noexcept { return any(_specifiers & BitInt); }

bool BuiltinTypeSpecifiers::is_unsigned() const noexcept { return any(_specifiers & Unsigned); }

} // namespace pepp::tc::c
