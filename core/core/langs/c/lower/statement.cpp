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
#include <algorithm>
#include <cstddef>
#include <stdexcept>
#include <utility>
#include <variant>
#include "core/compile/ir_ssa/value_class.hpp"
#include "core/langs/c/lower/condition.hpp"
#include "core/langs/c/lower/declaration.hpp"
#include "core/langs/c/lower/expression.hpp"
#include "core/langs/c/lower/types.hpp"
#include "core/langs/c/types/integer_value.hpp"
#include "core/math/bitmanip/mask.hpp"

namespace pepp::tc::c {

namespace {
// Places a ret, with a value unless the statement is 'return;', which the parser rejects outside a void function
// (C23 6.8.6.4p1).
std::expected<void, Unimplemented> lower_return(FunctionState &state, const ReturnStatement &returned) {
  if (!returned.value) {
    state.builder.place_jump({ssa::JumpOp::Ret});
    return {};
  }
  const auto value = is_record(returned.value->type.type) ? lower_record_value(state, *returned.value)
                                                          : lower_expression(state, *returned.value);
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

// Lower the body of a loop or switch, with 'break' and 'continue' jumping to the targets.
std::expected<void, Unimplemented> lower_break_continue_body(FunctionState &state, const Statement &body,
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
  if (const auto lowered = lower_break_continue_body(state, *statement.body, {end_block, header_block}); !lowered)
    return lowered;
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
  if (const auto lowered = lower_break_continue_body(state, *statement.body, {end_block, condition_block}); !lowered)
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
  if (const auto lowered = lower_break_continue_body(state, *statement.body, targets); !lowered) return lowered;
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

// Adds a case or default label to the jump of the enclosing switch, and returns the new block the label enters (C23
// 6.8.4.2p4).
ssa::Block *switch_label_block(FunctionState &state, const Label &label) {
  if (!state.switch_block) throw std::logic_error("lower_statement: a case or default label outside a switch");
  ssa::Jump &jump = state.switch_block->jump;
  auto &names = state.module_state.module.names;
  if (const auto *case_label = std::get_if<CaseLabel>(&label)) {
    ssa::Block *block = state.builder.new_block(names.intern("sw.bb"));
    jump.case_values.push_back(as_signed(case_label->value));
    jump.targets.push_back(ssa::BlockCall{block});
    return block;
  } else {
    ssa::Block *block = state.builder.new_block(names.intern("sw.default"));
    jump.targets[0].block = block;
    return block;
  }
}

// Enters the block of a label, then lowers the statement the label prefixes, since control continues across a label
// (C23 6.8.1p4).
std::expected<void, Unimplemented> lower_labeled_statement(FunctionState &state, const LabeledStatement &labeled) {
  const auto *label = std::get_if<IdentID>(&labeled.label);
  enter_block(state, label ? label_block(state, *label) : switch_label_block(state, labeled.label));
  if (!labeled.substatement) return {};
  return lower_statement(state, *labeled.substatement);
}

// Replace the switch ending a block with a jump to the target selected by a constant value (C23 6.8.4.2p5). Compare
// each case value and the constant in the width of the value's class.
void fold_constant_switch(FunctionState &state, ssa::Block *switch_block, ssa::Ref value, ssa::ValueClass cls) {
  const auto *constant = std::get_if<i64>(&state.builder.con_of(value).value);
  if (!constant) throw std::logic_error("lower_switch: a constant switch value is not an integer");
  const u64 width = bits::mask(ssa::size_of(cls));
  ssa::Jump &jump = switch_block->jump;
  const auto matches = [&](i64 case_value) {
    return (static_cast<u64>(case_value) & width) == (static_cast<u64>(*constant) & width);
  };
  const auto selected = std::ranges::find_if(jump.case_values, matches);
  const std::size_t target = selected == jump.case_values.end() ? 0 : selected - jump.case_values.begin() + 1;
  const ssa::BlockCall chosen = jump.targets[target];
  jump = {ssa::JumpOp::Jump, {}, {chosen}};
}

// Place a switch on the controlling expression, then lower the body. Each case and default label adds its block to the
// switch (C23 6.8.4.2p5). 'break' jumps to the end block (C23 6.8.6.3p2), and 'continue' jumps to the enclosing loop.
// With no default, the switch jumps to the end block when no case matches.
std::expected<void, Unimplemented> lower_switch(FunctionState &state, const SwitchStatement &statement) {
  const auto cls = value_class_of(statement.condition.type.type, state.layout());
  if (!cls) return std::unexpected(Unimplemented{statement.condition.site, "this switch condition"});
  const auto value = lower_operand(state, statement.condition);
  if (!value) return std::unexpected(value.error());
  ssa::Block *switch_block = state.builder.current();
  ssa::Block *end_block = state.builder.new_block(state.module_state.module.names.intern("sw.epilog"));
  state.builder.place_jump({ssa::JumpOp::Switch, *value, {ssa::BlockCall{}}});
  ssa::Block *const enclosing_switch_block = std::exchange(state.switch_block, switch_block);
  ssa::Block *const outer_continue =
      state.break_continue_stack.empty() ? nullptr : state.break_continue_stack.back().continue_block;
  const auto lowered = lower_break_continue_body(state, *statement.body, {end_block, outer_continue});
  state.switch_block = enclosing_switch_block;
  if (!lowered) return lowered;
  if (!switch_block->jump.targets[0].block) switch_block->jump.targets[0].block = end_block;
  if (value->kind == ssa::RefKind::Con) fold_constant_switch(state, switch_block, *value, *cls);
  enter_block(state, end_block);
  return {};
}

// Returns the targets of the innermost loop or switch. The parser rejects a 'continue' outside a loop and a 'break'
// outside a loop or switch.
const BreakContinue &innermost_break_continue(const FunctionState &state) {
  if (state.break_continue_stack.empty())
    throw std::logic_error("lower_statement: 'break' or 'continue' outside a loop or switch");
  return state.break_continue_stack.back();
}
} // namespace

std::expected<void, Unimplemented> lower_statement(FunctionState &state, const Statement &statement) {
  // A label or compound statement needs no block of its own, so it comes before the guard below, as Clang's
  // EmitSimpleStmt comes before EnsureInsertPoint.
  if (const auto *labeled = std::get_if<LabeledStatement>(&statement.node))
    return lower_labeled_statement(state, *labeled);
  else if (const auto *compound = std::get_if<CompoundStatement>(&statement.node))
    return lower_compound_statement(state, *compound);
  // Code after a jump is unreachable, so open a block that remove_unreachable_blocks drops later.
  if (!state.builder.current()) state.builder.switch_to_block(state.builder.new_block({}));
  if (const auto *returned = std::get_if<ReturnStatement>(&statement.node))
    return lower_return(state, *returned);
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
    branch_to(state, innermost_break_continue(state).break_block);
    return {};
  } else if (std::holds_alternative<ContinueStatement>(statement.node)) {
    branch_to(state, innermost_break_continue(state).continue_block);
    return {};
  } else if (const auto *switch_statement = std::get_if<SwitchStatement>(&statement.node))
    return lower_switch(state, *switch_statement);
  else if (const auto *go_to = std::get_if<GotoStatement>(&statement.node)) {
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
