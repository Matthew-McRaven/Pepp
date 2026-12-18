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

#include "core/langs/c/lower/expression.hpp"
#include <variant>
#include "core/langs/c/lower/types.hpp"
#include "core/langs/c/types/arithmetic.hpp"
#include "core/langs/c/types/integer_value.hpp"

namespace pepp::tc::c {

namespace {
std::unexpected<Unimplemented> unimplemented(const Expression &expression) {
  return std::unexpected(Unimplemented{expression.site, "this expression"});
}

// Returns the Ref of the sign-extended value. The class of the instruction using the Ref sets its width.
ssa::Ref lower_integer_constant(FunctionState &state, const Expression &expression, const IntegerConstant &constant) {
  return state.builder.get_con({as_signed({constant.value, expression.type.type})});
}

// Returns the Ref of the sum of two integers. The usual arithmetic conversions give both operands the type of the sum
// (C23 6.5.6p5, 6.3.1.8p1).
std::expected<ssa::Ref, Unimplemented> lower_addition(FunctionState &state, const Expression &expression,
                                                      const BinaryExpression &binary) {
  const auto cls = value_class_of(expression.type.type, state.module.layout);
  if (!cls || !is_integer(expression.type.type)) return unimplemented(expression);
  const auto lhs = lower_expression(state, *binary.lhs);
  if (!lhs) return lhs;
  const auto rhs = lower_expression(state, *binary.rhs);
  if (!rhs) return rhs;
  const ssa::Ref sum = state.builder.new_tmp(*cls);
  state.builder.place({ssa::Op::Add, *cls, sum, {*lhs, *rhs}});
  return sum;
}

// Returns the operand's Ref, since a conversion between rvalues of one class changes no bits.
std::expected<ssa::Ref, Unimplemented> lower_conversion(FunctionState &state, const Expression &expression,
                                                        const Conversion &conversion) {
  const Expression &operand = *conversion.operand;
  const auto from = value_class_of(operand.type.type, state.module.layout);
  const auto to = value_class_of(expression.type.type, state.module.layout);
  if (operand.category != ValueCategory::RValue || !from || from != to) return unimplemented(expression);
  return lower_expression(state, operand);
}
} // namespace

std::expected<ssa::Ref, Unimplemented> lower_expression(FunctionState &state, const Expression &expression) {
  if (const auto *constant = std::get_if<IntegerConstant>(&expression.node))
    return lower_integer_constant(state, expression, *constant);
  else if (const auto *group = std::get_if<ParenthesizedExpression>(&expression.node))
    return lower_expression(state, *group->inner);
  else if (const auto *binary = std::get_if<BinaryExpression>(&expression.node);
           binary && binary->op == expr::BinaryOp::Add)
    return lower_addition(state, expression, *binary);
  else if (const auto *conversion = std::get_if<Conversion>(&expression.node))
    return lower_conversion(state, expression, *conversion);
  else return unimplemented(expression);
}

} // namespace pepp::tc::c
