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

#include "core/compile/ir_tac/predicate.hpp"
#include <algorithm>
#include <array>
#include <utility>
#include "core/math/bitmanip/enums.hpp"

namespace pepp::tc::tac {

using namespace bits;
namespace {
struct PredicateInfo {
  Predicate predicate;
  std::string_view name;
  // Encodings the predicate compares.
  Encoding encodings;
  // The equivalent predicate for swapped operands.
  Predicate swapped;
  // The negated predicate, or None if the enum has none.
  Predicate inverse;
};

constexpr Encoding integers = Encoding::Bits;
constexpr Encoding floats = Encoding::Float;

// Indexed by Predicate.
constexpr std::array table{
    PredicateInfo{Predicate::None, "", Encoding{}, Predicate::None, Predicate::None},
    PredicateInfo{Predicate::Eq, "eq", integers | floats, Predicate::Eq, Predicate::Ne},
    PredicateInfo{Predicate::Ne, "ne", integers | floats, Predicate::Ne, Predicate::Eq},
    PredicateInfo{Predicate::Sge, "sge", integers, Predicate::Sle, Predicate::Slt},
    PredicateInfo{Predicate::Sgt, "sgt", integers, Predicate::Slt, Predicate::Sle},
    PredicateInfo{Predicate::Sle, "sle", integers, Predicate::Sge, Predicate::Sgt},
    PredicateInfo{Predicate::Slt, "slt", integers, Predicate::Sgt, Predicate::Sge},
    PredicateInfo{Predicate::Uge, "uge", integers, Predicate::Ule, Predicate::Ult},
    PredicateInfo{Predicate::Ugt, "ugt", integers, Predicate::Ult, Predicate::Ule},
    PredicateInfo{Predicate::Ule, "ule", integers, Predicate::Uge, Predicate::Ugt},
    PredicateInfo{Predicate::Ult, "ult", integers, Predicate::Ugt, Predicate::Uge},
    PredicateInfo{Predicate::Ge, "ge", floats, Predicate::Le, Predicate::None},
    PredicateInfo{Predicate::Gt, "gt", floats, Predicate::Lt, Predicate::None},
    PredicateInfo{Predicate::Le, "le", floats, Predicate::Ge, Predicate::None},
    PredicateInfo{Predicate::Lt, "lt", floats, Predicate::Gt, Predicate::None},
    PredicateInfo{Predicate::O, "o", floats, Predicate::O, Predicate::Uo},
    PredicateInfo{Predicate::Uo, "uo", floats, Predicate::Uo, Predicate::O},
};

static_assert(bits::in_enum_order(table, &PredicateInfo::predicate));
static_assert(table.size() == std::to_underlying(Predicate::Uo) + 1u);
} // namespace

std::string_view predicate_name(Predicate predicate) noexcept { return table[std::to_underlying(predicate)].name; }

std::optional<Predicate> find_predicate(std::string_view name) noexcept {
  const auto it = std::ranges::find(table, name, &PredicateInfo::name);
  // The entry for None has an empty name.
  if (it == table.end() || it->predicate == Predicate::None) return std::nullopt;
  return it->predicate;
}

Predicate swapped_predicate(Predicate predicate) noexcept { return table[std::to_underlying(predicate)].swapped; }

bool is_equality(Predicate predicate) noexcept { return predicate == Predicate::Eq || predicate == Predicate::Ne; }

bool is_gt(Predicate predicate) noexcept { return predicate == Predicate::Sgt || predicate == Predicate::Ugt; }

bool is_le(Predicate predicate) noexcept { return predicate == Predicate::Sle || predicate == Predicate::Ule; }

std::optional<Predicate> inverse_predicate(Predicate predicate) noexcept {
  const Predicate ret = table[std::to_underlying(predicate)].inverse;
  if (ret == Predicate::None) return std::nullopt;
  return ret;
}

bool applies_to(Predicate predicate, DataType type) noexcept {
  return value_class(type) && bits::any(table[std::to_underlying(predicate)].encodings & type.encoding);
}

} // namespace pepp::tc::tac
