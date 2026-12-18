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

#include "core/langs/c/lower/condition.hpp"
#include <variant>
#include "core/langs/c/lower/expression.hpp"
#include "core/langs/c/lower/types.hpp"
#include "core/langs/c/types/arithmetic.hpp"

namespace pepp::tc::c {

namespace {
// Ends the current block with a Brif on the value of an integer expression. Returns Unimplemented for any other type.
std::expected<void, Unimplemented> branch_on_value(FunctionState &state, const Expression &condition,
                                                   const ssa::BlockCall &on_true, const ssa::BlockCall &on_false) {
  if (!is_integer(condition.type.type) || !value_class_of(condition.type.type, state.module.layout))
    return std::unexpected(Unimplemented{condition.site, "this condition"});
  const auto value = lower_operand(state, condition);
  if (!value) return std::unexpected(value.error());
  state.builder.place_jump({ssa::JumpOp::Brif, *value, {on_true, on_false}});
  return {};
}

// Branches on the first operand of '&&' or '||'. One target is a new block that branches on the second operand. The
// other is the target for the result the first operand decides (C23 6.5.13p4, 6.5.14p4).
std::expected<void, Unimplemented> branch_on_logical_operator(FunctionState &state, const BinaryExpression &binary,
                                                              const ssa::BlockCall &on_true,
                                                              const ssa::BlockCall &on_false) {
  const ssa::BlockCall second{state.builder.new_block({})};
  const bool is_and = binary.op == expr::BinaryOp::LogicalAnd;
  if (const auto lowered = lower_condition(state, *binary.lhs, is_and ? second : on_true, is_and ? on_false : second);
      !lowered)
    return lowered;
  state.builder.switch_to_block(second.block);
  return lower_condition(state, *binary.rhs, on_true, on_false);
}
} // namespace

std::expected<void, Unimplemented> lower_condition(FunctionState &state, const Expression &condition,
                                                   const ssa::BlockCall &on_true, const ssa::BlockCall &on_false) {
  const Expression &inner = ignore_parens(condition);
  const auto *unary = std::get_if<UnaryExpression>(&inner.node);
  const auto *binary = std::get_if<BinaryExpression>(&inner.node);
  // Swap the targets for '!E', which is equivalent to '0 == E' (C23 6.5.3.3p5).
  if (unary && unary->op == expr::UnaryOp::LogicalNot)
    return lower_condition(state, *unary->operand, on_false, on_true);
  else if (binary && (binary->op == expr::BinaryOp::LogicalAnd || binary->op == expr::BinaryOp::LogicalOr))
    return branch_on_logical_operator(state, *binary, on_true, on_false);
  else return branch_on_value(state, inner, on_true, on_false);
}

std::expected<ssa::Ref, Unimplemented> lower_logical_operator(FunctionState &state, const Expression &expression) {
  const auto cls = value_class_of(expression.type.type, state.module.layout);
  if (!cls) return std::unexpected(Unimplemented{expression.site, "this expression"});
  ssa::Block *join = state.builder.new_block({});
  const ssa::Ref result = state.builder.append_block_param(join, *cls);
  const ssa::BlockCall one{join, {state.builder.get_con({i64{1}})}};
  const ssa::BlockCall zero{join, {ssa::zero_con}};
  if (const auto lowered = lower_condition(state, expression, one, zero); !lowered)
    return std::unexpected(lowered.error());
  state.builder.switch_to_block(join);
  return result;
}

} // namespace pepp::tc::c
