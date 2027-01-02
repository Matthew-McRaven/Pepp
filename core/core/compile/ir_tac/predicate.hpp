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
#pragma once

#include <optional>
#include <string_view>
#include "core/compile/ir_tac/data_type.hpp"
#include "core/integers.h"

namespace pepp::tc::tac {

// None, the predicate of an Operation built without one, must stay zero, since Operation stores it in unused bytes.
// Eq and Ne compare integers or floats, the S and U predicates integers, and the others floats.
enum class Predicate : u8 { None, Eq, Ne, Sge, Sgt, Sle, Slt, Uge, Ugt, Ule, Ult, Ge, Gt, Le, Lt, O, Uo };

// Returns the text form of the predicate (e.g., slt).
std::string_view predicate_name(Predicate predicate) noexcept;
// Returns the predicate with the given text form, or nullopt if there is none.
std::optional<Predicate> find_predicate(std::string_view name) noexcept;

// Returns the predicate that holds for swapped operands (e.g., sgt for slt).
Predicate swapped_predicate(Predicate predicate) noexcept;
// Returns true for eq and ne.
bool is_equality(Predicate predicate) noexcept;
// Returns true for sgt and ugt.
bool is_gt(Predicate predicate) noexcept;
// Returns true for sle and ule.
bool is_le(Predicate predicate) noexcept;
// Returns the negation of the predicate (e.g., sge for slt), or nullopt for None, ge, gt, le and lt.
std::optional<Predicate> inverse_predicate(Predicate predicate) noexcept;

// Returns true if the data type has a value class and the predicate compares its encoding.
bool applies_to(Predicate predicate, DataType type) noexcept;

} // namespace pepp::tc::tac
