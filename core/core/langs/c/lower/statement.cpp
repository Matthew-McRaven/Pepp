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

#include "core/langs/c/lower/statement.hpp"
#include <stdexcept>
#include <variant>
#include "core/langs/c/lower/condition.hpp"
#include "core/langs/c/lower/declaration.hpp"
#include "core/langs/c/lower/expression.hpp"

namespace pepp::tc::c {

namespace {
std::expected<void, Unimplemented> lower_return(FunctionState &state, const Statement &statement,
                                                const ReturnStatement &returned) {
  if (!returned.value) return std::unexpected(Unimplemented{statement.site, "a return without a value"});
  const auto value = lower_expression(state, *returned.value);
  if (!value) return std::unexpected(value.error());
  state.builder.place_jump({ssa::JumpOp::Ret, *value});
  return {};
}

std::expected<void, Unimplemented> lower_declaration_statement(FunctionState &state,
                                                               const DeclarationStatement &statement) {
  for (const Declaration &declaration : statement.declarations)
    if (const auto lowered = lower_local_declaration(state, declaration); !lowered) return lowered;
  return {};
}

std::expected<void, Unimplemented> lower_expression_statement(FunctionState &state,
                                                              const ExpressionStatement &statement) {
  if (!statement.expression) return {};
  // A discarded lvalue reaches here unconverted, so lower_operand loads it (C23 6.8.3p2).
  const auto value = lower_operand(state, *statement.expression);
  if (!value) return std::unexpected(value.error());
  return {};
}

// Jump from the current block to a block. Does nothing if no block is current.
void branch_to(FunctionState &state, ssa::Block *block) {
  if (state.builder.current()) state.builder.place_jump({ssa::JumpOp::Jump, {}, {ssa::BlockCall{block}}});
}

// Jump from the current block, if any, to a block, then make that block current.
void enter_block(FunctionState &state, ssa::Block *block) {
  branch_to(state, block);
  state.builder.switch_to_block(block);
}

// Without an 'else', the false target is the end block (C23 6.8.4.1p2).
std::expected<void, Unimplemented> lower_if(FunctionState &state, const IfStatement &statement) {
  ssa::Block *then_block = state.builder.new_block({});
  ssa::Block *end_block = state.builder.new_block({});
  ssa::Block *else_block = statement.when_false ? state.builder.new_block({}) : end_block;
  if (const auto lowered = lower_condition(state, statement.condition, ssa::BlockCall{then_block},
                                           ssa::BlockCall{else_block});
      !lowered)
    return lowered;
  enter_block(state, then_block);
  if (const auto lowered = lower_statement(state, *statement.when_true); !lowered) return lowered;
  branch_to(state, end_block);
  if (statement.when_false) {
    enter_block(state, else_block);
    if (const auto lowered = lower_statement(state, *statement.when_false); !lowered) return lowered;
    branch_to(state, end_block);
  }
  enter_block(state, end_block);
  return {};
}

// 'continue' and the end of the body jump to the header block, which tests the controlling expression (C23 6.8.5.1p1,
// 6.8.6.2p2).
std::expected<void, Unimplemented> lower_while(FunctionState &state, const WhileStatement &statement) {
  ssa::Block *header_block = state.builder.new_block({});
  ssa::Block *end_block = state.builder.new_block({});
  ssa::Block *body_block = state.builder.new_block({});
  enter_block(state, header_block);
  if (const auto lowered =
          lower_condition(state, statement.condition, ssa::BlockCall{body_block}, ssa::BlockCall{end_block});
      !lowered)
    return lowered;
  enter_block(state, body_block);
  state.break_continue_stack.push_back({end_block, header_block});
  const auto lowered = lower_statement(state, *statement.body);
  state.break_continue_stack.pop_back();
  if (!lowered) return lowered;
  branch_to(state, header_block);
  enter_block(state, end_block);
  return {};
}

// Returns the targets of the innermost loop. The parser rejects a 'continue' outside a loop and a 'break' outside a
// loop or switch.
const BreakContinue &innermost_loop(const FunctionState &state) {
  if (state.break_continue_stack.empty())
    throw std::logic_error("lower_statement: 'break' or 'continue' outside a loop");
  return state.break_continue_stack.back();
}
} // namespace

std::expected<void, Unimplemented> lower_statement(FunctionState &state, const Statement &statement) {
  // Code after a jump is unreachable unless a label targets it, so open a block that remove_unreachable_blocks drops
  // later.
  if (!state.builder.current()) state.builder.switch_to_block(state.builder.new_block({}));
  if (const auto *returned = std::get_if<ReturnStatement>(&statement.node))
    return lower_return(state, statement, *returned);
  else if (const auto *compound = std::get_if<CompoundStatement>(&statement.node))
    return lower_compound_statement(state, *compound);
  else if (const auto *declarations = std::get_if<DeclarationStatement>(&statement.node))
    return lower_declaration_statement(state, *declarations);
  else if (const auto *expression = std::get_if<ExpressionStatement>(&statement.node))
    return lower_expression_statement(state, *expression);
  else if (const auto *if_statement = std::get_if<IfStatement>(&statement.node)) return lower_if(state, *if_statement);
  else if (const auto *while_statement = std::get_if<WhileStatement>(&statement.node))
    return lower_while(state, *while_statement);
  else if (std::holds_alternative<BreakStatement>(statement.node)) {
    branch_to(state, innermost_loop(state).break_block);
    return {};
  } else if (std::holds_alternative<ContinueStatement>(statement.node)) {
    branch_to(state, innermost_loop(state).continue_block);
    return {};
  } else return std::unexpected(Unimplemented{statement.site, "this statement"});
}

std::expected<void, Unimplemented> lower_compound_statement(FunctionState &state, const CompoundStatement &compound) {
  for (const Statement &statement : compound.statements)
    if (const auto lowered = lower_statement(state, statement); !lowered) return lowered;
  return {};
}

} // namespace pepp::tc::c
