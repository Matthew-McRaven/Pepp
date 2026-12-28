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
#include "core/langs/c/types/floating_value.hpp"
#include <cfloat>
#include <cmath>
#include <limits>
#include "core/langs/c/types/arithmetic.hpp"
#include "core/langs/c/types/builtin.hpp"
#include "core/macros.hpp"

namespace pepp::tc::c {

// The compiler computes target arithmetic on the host, so float and double must be binary32 and binary64, and each
// operation must use the format of its operands. Narrowing overflow then gives infinity.
static_assert(std::numeric_limits<float>::is_iec559 && std::numeric_limits<double>::is_iec559);
static_assert(FLT_EVAL_METHOD == 0);

namespace {

// Returns the number rounded to the format of the type. Convert straight from the source type, since a 64-bit integer
// converted to float through double rounds twice.
template <typename Number> FloatingValue rounded(Number number, TypeRef type) noexcept {
  const bool is_binary32 = std::get<const BuiltinType *>(type)->spec.size == sizeof(float);
  const double value = is_binary32 ? static_cast<float>(number) : static_cast<double>(number);
  // x86 and Arm hosts set different sign bits in a default NaN, so replace every NaN with one positive quiet NaN.
  if (std::isnan(value)) return {std::copysign(std::numeric_limits<double>::quiet_NaN(), 1.0), type};
  else return {value, type};
}

} // namespace

bool is_nonzero(const ArithmeticValue &value) noexcept {
  if (const auto *integer = std::get_if<IntegerValue>(&value)) return integer->bits != 0;
  else return std::get<FloatingValue>(value).value != 0;
}

std::expected<ArithmeticValue, IntegerError> convert_arithmetic(ArithmeticValue value, TypeRef target) noexcept {
  const bool to_integer = is_integer(target);
  if (const auto *integer = std::get_if<IntegerValue>(&value)) {
    if (to_integer) return convert_integer(*integer, target);
    else if (is_negative(*integer)) return rounded(as_signed(*integer), target);
    else return rounded(integer->bits, target);
  } else if (const double source = std::get<FloatingValue>(value).value; to_integer)
    return convert_floating(source, target);
  else return rounded(source, target);
}

ArithmeticValue apply_unary(expr::UnaryOp op, FloatingValue operand, TypeRef result) noexcept {
  using enum expr::UnaryOp;
  switch (op) {
  case Plus: return FloatingValue{operand.value, result};
  // rounded() replaces every NaN with a positive one, so return the negation unrounded.
  case Minus: return FloatingValue{-operand.value, result};
  case LogicalNot: return IntegerValue{operand.value == 0, result};
  default: PEPP_UNREACHABLE();
  }
}

ArithmeticValue apply_binary(expr::BinaryOp op, FloatingValue lhs, FloatingValue rhs, TypeRef result) noexcept {
  using enum expr::BinaryOp;
  const double left = lhs.value, right = rhs.value;
  switch (op) {
  // Computing in double then narrowing gives the binary32 result for '+', '-', '*' and '/', since the 53-bit
  // significand of double is at least 2 * 24 + 2 bits, where 24 is the width of float's.
  case Add: return rounded(left + right, result);
  case Subtract: return rounded(left - right, result);
  case Multiply: return rounded(left * right, result);
  case Divide: return rounded(left / right, result);
  case Less: return IntegerValue{left < right, result};
  case LessEqual: return IntegerValue{left <= right, result};
  case Greater: return IntegerValue{left > right, result};
  case GreaterEqual: return IntegerValue{left >= right, result};
  case Equal: return IntegerValue{left == right, result};
  case NotEqual: return IntegerValue{left != right, result};
  default: PEPP_UNREACHABLE();
  }
}

} // namespace pepp::tc::c
