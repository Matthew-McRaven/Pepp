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
#include <variant>
#include "core/langs/c/ast/constant_expression.hpp"
#include "core/langs/c/lower/debug_location.hpp"
#include "core/langs/c/lower/expression.hpp"
#include "core/langs/c/lower/types.hpp"
#include "core/langs/c/types/integer_value.hpp"

namespace pepp::tc::c {

namespace {
// Returns the value class of an integer or pointer expression.
tac::ValueClass require_value_class(const FunctionState &state, const Expression &expression) {
  const auto cls = value_class_of(expression.type.type, state.layout());
  if (!cls) throw unimplemented(expression);
  return *cls;
}

// Ends the current block with a Brif on the value of an integer or pointer expression.
void branch_on_value(FunctionState &state, const Expression &condition, const tac::BlockCall &on_true,
                     const tac::BlockCall &on_false) {
  if (!value_class_of(condition.type.type, state.layout())) throw LowerError{LowerErrorCode::Condition, condition.site};
  const auto value = lower_condition_value(state, condition);
  const ApplyDebugLocation location(state, condition.site);
  state.builder.set_terminator({tac::TerminatorOp::Brif, value, {on_true, on_false}});
}

// Branches on the first operand of '&&' or '||'. If the second operand decides the result, a new block branches on it
// (C23 6.5.13p4, 6.5.14p4).
void branch_on_logical_operator(FunctionState &state, const BinaryExpression &binary, const tac::BlockCall &on_true,
                                const tac::BlockCall &on_false) {
  const tac::BlockCall second{state.fn.new_block({})};
  const bool is_and = binary.op == expr::BinaryOp::LogicalAnd;
  lower_condition(state, *binary.lhs, is_and ? second : on_true, is_and ? on_false : second);
  state.builder.switch_to_block(second.block);
  lower_condition(state, *binary.rhs, on_true, on_false);
}

// A new block that evaluates the second or third operand of a '?:'.
struct OperandBlock {
  tac::Block *block;
  const Expression *expression;
};

// Ends the current block with a branch on the first operand of a '?:' (C23 6.5.15p5). Returns new blocks that evaluate
// the second and third operands, in that order.
std::array<OperandBlock, 2> branch_to_operands(FunctionState &state, const ConditionalExpression &conditional) {
  const std::array operands{OperandBlock{state.fn.new_block({}), conditional.when_true},
                            OperandBlock{state.fn.new_block({}), conditional.when_false}};
  const tac::BlockCall second{operands[0].block};
  const tac::BlockCall third{operands[1].block};
  lower_condition(state, *conditional.condition, second, third);
  return operands;
}

// Branches on the first operand of a '?:' to new blocks, each of which branches on its operand to the two given blocks.
void branch_on_conditional_operator(FunctionState &state, const ConditionalExpression &conditional,
                                    const tac::BlockCall &on_true, const tac::BlockCall &on_false) {
  const auto operands = branch_to_operands(state, conditional);
  for (const auto &[block, expression] : operands) {
    state.builder.switch_to_block(block);
    lower_condition(state, *expression, on_true, on_false);
  }
}
} // namespace

tac::Ref lower_condition_value(FunctionState &state, const Expression &condition) {
  const auto constant = evaluate_arithmetic_constant(condition, state.layout());
  const auto *integer = constant ? std::get_if<IntegerValue>(&*constant) : nullptr;
  return integer ? state.fn.get_con({as_signed(*integer)}) : lower_lvalue_conversion(state, condition);
}

void lower_condition(FunctionState &state, const Expression &condition, const tac::BlockCall &on_true,
                     const tac::BlockCall &on_false) {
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

tac::Ref lower_logical_operator(FunctionState &state, const Expression &expression) {
  const auto cls = require_value_class(state, expression);
  tac::Block *join = state.fn.new_block({});
  const tac::Ref result = state.builder.append_block_param(join, cls);
  const tac::BlockCall one{join, {state.fn.get_con({i64{1}})}};
  const tac::BlockCall zero{join, {tac::zero_con}};
  lower_condition(state, expression, one, zero);
  state.builder.switch_to_block(join);
  return result;
}

tac::Ref lower_conditional_operator(FunctionState &state, const Expression &expression,
                                    const ConditionalExpression &conditional) {
  tac::Block *join = state.fn.new_block({});
  tac::Ref result;
  if (is_record(expression.type.type))
    result = state.builder.append_block_param(join, tac::pointer_class(state.layout()).value());
  else if (!is_void(expression.type.type))
    result = state.builder.append_block_param(join, require_value_class(state, expression));
  const auto operands = branch_to_operands(state, conditional);
  for (const auto &[block, operand] : operands) {
    state.builder.switch_to_block(block);
    const tac::Ref value = lower_any_expression(state, *operand);
    if (result) state.builder.set_jump(join, {value});
    else state.builder.set_jump(join, {});
  }
  state.builder.switch_to_block(join);
  return result;
}

} // namespace pepp::tc::c
