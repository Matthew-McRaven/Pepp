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
#include <catch/catch.hpp>
#include <cmath>
#include <limits>
#include "core/langs/c/context.hpp"
#include "core/langs/c/types/builtin.hpp"

TEST_CASE("C floating values follow C semantics for their type",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:unit][arch:*]") {
  using namespace pepp::tc;
  using namespace pepp::tc::c;
  using namespace pepp::tc::expr;

  CompileContext ctx(pep10_data_layout());
  auto &builtins = ctx.builtin_types();
  const TypeRef int_type = builtins.get(IntKind::Int), llong_type = builtins.get(IntKind::LLong);
  const TypeRef float_type = builtins.get(BuiltinKind::Float), double_type = builtins.get(BuiltinKind::Double);
  const auto float_value = [&](double value) { return FloatingValue{value, float_type}; };
  const auto double_value = [&](double value) { return FloatingValue{value, double_type}; };
  const double infinity = std::numeric_limits<double>::infinity();

  CHECK(apply_binary(BinaryOp::Add, float_value(0.1f), float_value(0.2f), float_type) ==
        ArithmeticValue{float_value(0.1f + 0.2f)});
  // The low 1 puts the value above a float midpoint, so one rounding gives 2^53 + 2^30. A double intermediate drops
  // that 1 and gives 2^53.
  CHECK(convert_arithmetic(IntegerValue{0x20000020000001, llong_type}, float_type) ==
        ArithmeticValue{float_value(0x1p53 + 0x1p30)});
  // Pep/10's int is 16 bits, so this pattern is -1.
  CHECK(convert_arithmetic(IntegerValue{0xFFFF, int_type}, double_type) == ArithmeticValue{double_value(-1)});
  CHECK(apply_binary(BinaryOp::Divide, double_value(1), double_value(0), double_type) ==
        ArithmeticValue{double_value(infinity)});
  const auto nan =
      std::get<FloatingValue>(apply_binary(BinaryOp::Divide, double_value(0), double_value(0), double_type)).value;
  CHECK(std::isnan(nan));
  CHECK_FALSE(std::signbit(nan));
  CHECK(convert_arithmetic(double_value(infinity), int_type) == std::unexpected(IntegerError::Overflow));
}
