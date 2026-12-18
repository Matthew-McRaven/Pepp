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
// Places a ret, with a value unless the statement is 'return;', which the parser rejects outside a void function
// (C23 6.8.6.4p1).
std::expected<void, Unimplemented> lower_return(FunctionState &state, const ReturnStatement &returned) {
  if (!returned.value) {
    state.builder.place_jump({ssa::JumpOp::Ret});
    return {};
  }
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

// Lower an expression evaluated for its side effects (C23 6.8.3p2, 6.8.5.3p1). The parser leaves a discarded lvalue
// unconverted, so lower_operand loads it.
std::expected<void, Unimplemented> lower_discarded_expression(FunctionState &state, const Expression &expression) {
  const auto value = lower_operand(state, expression);
  if (!value) return std::unexpected(value.error());
  return {};
}

std::expected<void, Unimplemented> lower_expression_statement(FunctionState &state,
                                                              const ExpressionStatement &statement) {
  if (!statement.expression) return {};
  return lower_discarded_expression(state, *statement.expression);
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

// Lower a condition that jumps to one of two blocks.
std::expected<void, Unimplemented> branch_on(FunctionState &state, const Expression &condition, ssa::Block *on_true,
                                             ssa::Block *on_false) {
  return lower_condition(state, condition, ssa::BlockCall{on_true}, ssa::BlockCall{on_false});
}

// Without an 'else', the false target is the end block (C23 6.8.4.1p2).
std::expected<void, Unimplemented> lower_if(FunctionState &state, const IfStatement &statement) {
  ssa::Block *then_block = state.builder.new_block({});
  ssa::Block *end_block = state.builder.new_block({});
  ssa::Block *else_block = statement.when_false ? state.builder.new_block({}) : end_block;
  if (const auto lowered = branch_on(state, statement.condition, then_block, else_block); !lowered) return lowered;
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

// Lower a loop body with 'break' and 'continue' jumping to the blocks of that loop.
std::expected<void, Unimplemented> lower_loop_body(FunctionState &state, const Statement &body,
                                                   const BreakContinue &targets) {
  state.break_continue_stack.push_back(targets);
  const auto lowered = lower_statement(state, body);
  state.break_continue_stack.pop_back();
  return lowered;
}

// 'continue' and the end of the body jump to the header block, which tests the controlling expression (C23 6.8.5.1p1,
// 6.8.6.2p2).
std::expected<void, Unimplemented> lower_while(FunctionState &state, const WhileStatement &statement) {
  ssa::Block *header_block = state.builder.new_block({});
  ssa::Block *end_block = state.builder.new_block({});
  ssa::Block *body_block = state.builder.new_block({});
  enter_block(state, header_block);
  if (const auto lowered = branch_on(state, statement.condition, body_block, end_block); !lowered) return lowered;
  enter_block(state, body_block);
  if (const auto lowered = lower_loop_body(state, *statement.body, {end_block, header_block}); !lowered) return lowered;
  branch_to(state, header_block);
  enter_block(state, end_block);
  return {};
}

// 'continue' jumps to the condition block, which tests the controlling expression after the body (C23 6.8.5.2p1,
// 6.8.6.2p2).
std::expected<void, Unimplemented> lower_do(FunctionState &state, const DoStatement &statement) {
  ssa::Block *body_block = state.builder.new_block({});
  ssa::Block *condition_block = state.builder.new_block({});
  ssa::Block *end_block = state.builder.new_block({});
  enter_block(state, body_block);
  if (const auto lowered = lower_loop_body(state, *statement.body, {end_block, condition_block}); !lowered)
    return lowered;
  enter_block(state, condition_block);
  if (const auto lowered = branch_on(state, statement.condition, body_block, end_block); !lowered) return lowered;
  enter_block(state, end_block);
  return {};
}

// 'continue' jumps to the increment block (C23 6.8.6.2p2, 6.8.5.3p1), or to the header block without an increment.
// Without a condition, the body starts in the header block (C23 6.8.5.3p2).
std::expected<void, Unimplemented> lower_for(FunctionState &state, const ForStatement &statement) {
  if (statement.init) {
    if (const auto lowered = lower_statement(state, *statement.init); !lowered) return lowered;
  }
  ssa::Block *header_block = state.builder.new_block({});
  ssa::Block *end_block = state.builder.new_block({});
  ssa::Block *increment_block = statement.increment ? state.builder.new_block({}) : nullptr;
  enter_block(state, header_block);
  if (statement.condition) {
    ssa::Block *body_block = state.builder.new_block({});
    if (const auto lowered = branch_on(state, *statement.condition, body_block, end_block); !lowered) return lowered;
    enter_block(state, body_block);
  }
  const BreakContinue targets{end_block, increment_block ? increment_block : header_block};
  if (const auto lowered = lower_loop_body(state, *statement.body, targets); !lowered) return lowered;
  if (increment_block) {
    enter_block(state, increment_block);
    if (const auto lowered = lower_discarded_expression(state, *statement.increment); !lowered) return lowered;
  }
  branch_to(state, header_block);
  enter_block(state, end_block);
  return {};
}

// Returns the block of a label. The first goto or label to use it creates the block.
ssa::Block *label_block(FunctionState &state, IdentID label) {
  const auto [entry, inserted] = state.labels.try_emplace(label);
  if (inserted) entry->second = state.builder.new_block(state.module_state.intern_name(label));
  return entry->second;
}

// Enters the block of an identifier label, then lowers the statement the label prefixes, since control continues across
// a label (C23 6.8.1p4). Returns Unimplemented for a case or default label until switch is lowered.
std::expected<void, Unimplemented> lower_labeled_statement(FunctionState &state, const SourceSite &site,
                                                           const LabeledStatement &labeled) {
  const auto *label = std::get_if<IdentID>(&labeled.label);
  if (!label) return std::unexpected(Unimplemented{site, "a case or default label"});
  enter_block(state, label_block(state, *label));
  if (!labeled.substatement) return {};
  return lower_statement(state, *labeled.substatement);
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
  // Enter a label's block before the guard below, which opens a fresh block after a jump.
  if (const auto *labeled = std::get_if<LabeledStatement>(&statement.node))
    return lower_labeled_statement(state, statement.site, *labeled);
  // Code after a jump is unreachable, so open a block that remove_unreachable_blocks drops later.
  if (!state.builder.current()) state.builder.switch_to_block(state.builder.new_block({}));
  if (const auto *returned = std::get_if<ReturnStatement>(&statement.node))
    return lower_return(state, *returned);
  else if (const auto *compound = std::get_if<CompoundStatement>(&statement.node))
    return lower_compound_statement(state, *compound);
  else if (const auto *declarations = std::get_if<DeclarationStatement>(&statement.node))
    return lower_declaration_statement(state, *declarations);
  else if (const auto *expression = std::get_if<ExpressionStatement>(&statement.node))
    return lower_expression_statement(state, *expression);
  else if (const auto *if_statement = std::get_if<IfStatement>(&statement.node)) return lower_if(state, *if_statement);
  else if (const auto *while_statement = std::get_if<WhileStatement>(&statement.node))
    return lower_while(state, *while_statement);
  else if (const auto *do_statement = std::get_if<DoStatement>(&statement.node)) return lower_do(state, *do_statement);
  else if (const auto *for_statement = std::get_if<ForStatement>(&statement.node))
    return lower_for(state, *for_statement);
  else if (std::holds_alternative<BreakStatement>(statement.node)) {
    branch_to(state, innermost_loop(state).break_block);
    return {};
  } else if (std::holds_alternative<ContinueStatement>(statement.node)) {
    branch_to(state, innermost_loop(state).continue_block);
    return {};
  } else if (const auto *go_to = std::get_if<GotoStatement>(&statement.node)) {
    // A goto jumps to the statement prefixed by its label (C23 6.8.6.1p2).
    branch_to(state, label_block(state, go_to->label));
    return {};
  } else return std::unexpected(Unimplemented{statement.site, "this statement"});
}

std::expected<void, Unimplemented> lower_compound_statement(FunctionState &state, const CompoundStatement &compound) {
  for (const Statement &statement : compound.statements)
    if (const auto lowered = lower_statement(state, statement); !lowered) return lowered;
  return {};
}

} // namespace pepp::tc::c
