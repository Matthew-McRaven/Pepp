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
#include <optional>
#include "core/compile/ir_ssa/operation.hpp"
#include "core/compile/ir_ssa/run_error_code.hpp"
#include "core/compile/ir_ssa/value_class.hpp"
#include "core/integers.h"

namespace pepp::tc::ssa {

// Computes an operation whose value depends only on its operands, and masks the result to the class's width. Operands
// are raw bits. Floating-point arithmetic, comparisons and conversions are unsupported.
std::expected<u64, RunErrorCode> evaluate(const Operation &operation, ValueClass cls, u64 lhs, u64 rhs);

// Extends the value from the type's width to 64 bits. Returns nullopt for a type other than Signed or Unsigned.
std::optional<u64> extended_value(DataType type, u64 value) noexcept;

} // namespace pepp::tc::ssa
