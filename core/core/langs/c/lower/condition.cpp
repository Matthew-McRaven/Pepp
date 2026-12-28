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
#include <array>
#include <string_view>
#include <variant>
#include "core/langs/c/lower/debug_location.hpp"
#include "core/langs/c/lower/expression.hpp"
#include "core/langs/c/lower/types.hpp"

namespace pepp::tc::c {

namespace {
// Returns the value class of an integer or pointer expression, or Unimplemented for any other type.
std::expected<ssa::ValueClass, Unimplemented> value_class_or_unimplemented(const FunctionState &state,
                                                                            const Expression &expression,
                                                                            std::string_view construct) {
  const auto cls = value_class_of(expression.type.type, state.layout());
  if (!cls) return std::unexpected(Unimplemented{expression.site, construct});
  return *cls;
}

// Ends the current block with a Brif on the value of an integer or pointer expression. Returns Unimplemented for any
// other type.
std::expected<void, Unimplemented> branch_on_value(FunctionState &state, const Expression &condition,
                                                   const ssa::BlockCall &on_true, const ssa::BlockCall &on_false) {
  if (const auto cls = value_class_or_unimplemented(state, condition, "this condition"); !cls)
    return std::unexpected(cls.error());
  const auto value = lower_operand(state, condition);
  if (!value) return std::unexpected(value.error());
  const ApplyDebugLocation location(state, condition.site);
  state.builder.place_terminator({ssa::TerminatorOp::Brif, *value, {on_true, on_false}});
  return {};
}

// Branches on the first operand of '&&' or '||'. If the second operand decides the result, a new block branches on it
// (C23 6.5.13p4, 6.5.14p4).
std::expected<void, Unimplemented> branch_on_logical_operator(FunctionState &state, const BinaryExpression &binary,
                                                              const ssa::BlockCall &on_true,
                                                              const ssa::BlockCall &on_false) {
  const ssa::BlockCall second{state.fn.new_block({})};
  const bool is_and = binary.op == expr::BinaryOp::LogicalAnd;
  if (const auto lowered = lower_condition(state, *binary.lhs, is_and ? second : on_true, is_and ? on_false : second);
      !lowered)
    return lowered;
  state.builder.switch_to_block(second.block);
  return lower_condition(state, *binary.rhs, on_true, on_false);
}

// A new block that evaluates the second or third operand of a '?:'.
struct OperandBlock {
  ssa::Block *block;
  const Expression *expression;
};

// Ends the current block with a branch on the first operand of a '?:' (C23 6.5.15p5). Returns new blocks that evaluate
// the second and third operands, in that order.
std::expected<std::array<OperandBlock, 2>, Unimplemented> branch_to_operands(FunctionState &state,
                                                                             const ConditionalExpression &conditional) {
  const std::array operands{OperandBlock{state.fn.new_block({}), conditional.when_true},
                            OperandBlock{state.fn.new_block({}), conditional.when_false}};
  const ssa::BlockCall second{operands[0].block};
  const ssa::BlockCall third{operands[1].block};
  if (const auto lowered = lower_condition(state, *conditional.condition, second, third); !lowered)
    return std::unexpected(lowered.error());
  return operands;
}

// Branches on the first operand of a '?:' to new blocks, each of which branches on its operand to the two given blocks.
std::expected<void, Unimplemented> branch_on_conditional_operator(FunctionState &state,
                                                                  const ConditionalExpression &conditional,
                                                                  const ssa::BlockCall &on_true,
                                                                  const ssa::BlockCall &on_false) {
  const auto operands = branch_to_operands(state, conditional);
  if (!operands) return std::unexpected(operands.error());
  for (const auto &[block, expression] : *operands) {
    state.builder.switch_to_block(block);
    if (const auto lowered = lower_condition(state, *expression, on_true, on_false); !lowered) return lowered;
  }
  return {};
}
} // namespace

std::expected<void, Unimplemented> lower_condition(FunctionState &state, const Expression &condition,
                                                   const ssa::BlockCall &on_true, const ssa::BlockCall &on_false) {
  const Expression &inner = ignore_parens(condition);
  const auto *unary = std::get_if<UnaryExpression>(&inner.node);
  const auto *binary = std::get_if<BinaryExpression>(&inner.node);
  const auto *conditional = std::get_if<ConditionalExpression>(&inner.node);
  // Swap the true and false blocks for '!E', which is equivalent to '0 == E' (C23 6.5.3.3p5).
  if (unary && unary->op == expr::UnaryOp::LogicalNot)
    return lower_condition(state, *unary->operand, on_false, on_true);
  else if (binary && (binary->op == expr::BinaryOp::LogicalAnd || binary->op == expr::BinaryOp::LogicalOr))
    return branch_on_logical_operator(state, *binary, on_true, on_false);
  else if (conditional) return branch_on_conditional_operator(state, *conditional, on_true, on_false);
  else return branch_on_value(state, inner, on_true, on_false);
}

std::expected<ssa::Ref, Unimplemented> lower_logical_operator(FunctionState &state, const Expression &expression) {
  const auto cls = value_class_or_unimplemented(state, expression, "this expression");
  if (!cls) return std::unexpected(cls.error());
  ssa::Block *join = state.fn.new_block({});
  const ssa::Ref result = state.builder.append_block_param(join, *cls);
  const ssa::BlockCall one{join, {state.fn.get_con({i64{1}})}};
  const ssa::BlockCall zero{join, {ssa::zero_con}};
  if (const auto lowered = lower_condition(state, expression, one, zero); !lowered)
    return std::unexpected(lowered.error());
  state.builder.switch_to_block(join);
  return result;
}

std::expected<ssa::Ref, Unimplemented> lower_conditional_operator(FunctionState &state, const Expression &expression,
                                                                  const ConditionalExpression &conditional) {
  const auto cls = value_class_or_unimplemented(state, expression, "this expression");
  if (!cls) return std::unexpected(cls.error());
  ssa::Block *join = state.fn.new_block({});
  const ssa::Ref result = state.builder.append_block_param(join, *cls);
  const auto operands = branch_to_operands(state, conditional);
  if (!operands) return std::unexpected(operands.error());
  for (const auto &[block, operand] : *operands) {
    state.builder.switch_to_block(block);
    const auto value = lower_operand(state, *operand);
    if (!value) return value;
    state.builder.place_jump(join, {*value});
  }
  state.builder.switch_to_block(join);
  return result;
}

} // namespace pepp::tc::c
