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
#include <variant>
#include "core/langs/c/lower/declaration.hpp"
#include "core/langs/c/lower/expression.hpp"

namespace pepp::tc::c {

namespace {
std::expected<void, Unimplemented> lower_return(FunctionState &state, const Statement &statement,
                                                const ReturnStatement &returned) {
  if (!returned.value) return std::unexpected(Unimplemented{statement.site, "a return without a value"});
  const auto value = lower_expression(state, *returned.value);
  if (!value) return std::unexpected(value.error());
  state.builder.place_jump(state.current, {ssa::JumpOp::Ret, *value});
  state.current = nullptr;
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
} // namespace

std::expected<void, Unimplemented> lower_statement(FunctionState &state, const Statement &statement) {
  // Only a label makes code after a jump reachable, and lowering rejects labels for now.
  if (!state.current) return std::unexpected(Unimplemented{statement.site, "a statement after a jump"});
  else if (const auto *returned = std::get_if<ReturnStatement>(&statement.node))
    return lower_return(state, statement, *returned);
  else if (const auto *compound = std::get_if<CompoundStatement>(&statement.node))
    return lower_compound_statement(state, *compound);
  else if (const auto *declarations = std::get_if<DeclarationStatement>(&statement.node))
    return lower_declaration_statement(state, *declarations);
  else if (const auto *expression = std::get_if<ExpressionStatement>(&statement.node))
    return lower_expression_statement(state, *expression);
  else return std::unexpected(Unimplemented{statement.site, "this statement"});
}

std::expected<void, Unimplemented> lower_compound_statement(FunctionState &state, const CompoundStatement &compound) {
  for (const Statement &statement : compound.statements)
    if (const auto lowered = lower_statement(state, statement); !lowered) return lowered;
  return {};
}

} // namespace pepp::tc::c
