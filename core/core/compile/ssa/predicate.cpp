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
 * Portions of this file are derived from QBE under the MIT License.
 *
 * (c) 2015-2026 Quentin Carbonneaux <quentin@c9x.me>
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

#include "core/compile/ssa/predicate.hpp"
#include <array>
#include <cstddef>
#include <utility>

namespace pepp::tc::ssa {

namespace {
struct PredicateInfo {
  Predicate predicate;
  std::string_view name;
  // Empty if the predicate rejects integer operands.
  std::optional<OpFlags> integer;
  // Empty if the predicate rejects floating-point operands.
  std::optional<OpFlags> floating;
};

constexpr OpFlags foldable{.can_fold = true};
constexpr OpFlags commutative{.can_fold = true, .commutative = true};

// Indexed by Predicate.
constexpr std::array table{
    PredicateInfo{Predicate::None, "", std::nullopt, std::nullopt},
    PredicateInfo{Predicate::Eq, "eq",
                  OpFlags{.can_fold = true, .has_identity = true, .identity_is_one = true, .commutative = true},
                  commutative},
    PredicateInfo{Predicate::Ne, "ne", OpFlags{.can_fold = true, .has_identity = true, .commutative = true},
                  commutative},
    PredicateInfo{Predicate::Sge, "sge", foldable, std::nullopt},
    PredicateInfo{Predicate::Sgt, "sgt", foldable, std::nullopt},
    PredicateInfo{Predicate::Sle, "sle", foldable, std::nullopt},
    PredicateInfo{Predicate::Slt, "slt", foldable, std::nullopt},
    PredicateInfo{Predicate::Uge, "uge", foldable, std::nullopt},
    PredicateInfo{Predicate::Ugt, "ugt", foldable, std::nullopt},
    PredicateInfo{Predicate::Ule, "ule", foldable, std::nullopt},
    PredicateInfo{Predicate::Ult, "ult", foldable, std::nullopt},
    PredicateInfo{Predicate::Ge, "ge", std::nullopt, foldable},
    PredicateInfo{Predicate::Gt, "gt", std::nullopt, foldable},
    PredicateInfo{Predicate::Le, "le", std::nullopt, foldable},
    PredicateInfo{Predicate::Lt, "lt", std::nullopt, foldable},
    PredicateInfo{Predicate::O, "o", std::nullopt, commutative},
    PredicateInfo{Predicate::Uo, "uo", std::nullopt, commutative},
};

// Returns true if each table entry sits at the index of its Predicate.
constexpr bool in_enum_order() {
  for (std::size_t i = 0; i < table.size(); ++i)
    if (std::to_underlying(table[i].predicate) != i) return false;
  return table.size() == std::to_underlying(Predicate::Uo) + 1u;
}
static_assert(in_enum_order());
} // namespace

std::string_view predicate_name(Predicate predicate) noexcept { return table[std::to_underlying(predicate)].name; }

std::optional<OpFlags> compare_flags(Predicate predicate, DataType type) noexcept {
  const auto &info = table[std::to_underlying(predicate)];
  if (!value_class(type)) return std::nullopt;
  else if (type.encoding == Encoding::Float) return info.floating;
  else if (type.encoding != Encoding::Bits || !info.integer) return std::nullopt;
  auto result = *info.integer;
  if (value_class(type) == ValueClass::I64) {
    result.has_identity = false;
    result.identity_is_one = false;
  }
  return result;
}

} // namespace pepp::tc::ssa
