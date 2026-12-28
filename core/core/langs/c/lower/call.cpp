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

#include "core/langs/c/lower/call.hpp"
#include <variant>
#include <vector>
#include "core/langs/c/lower/expression.hpp"
#include "core/langs/c/lower/function_info.hpp"

namespace pepp::tc::c {

tac::Ref lower_call(FunctionState &state, const Expression &expression, const CallExpression &call) {
  const FunctionType &type = *pointee_function_of(call.callee->type.type);
  if (type.prototype == Prototype::None) throw LowerError{LowerErrorCode::NoPrototype, expression.site};
  auto info = arrange_free_function_call(state.module_state, type, call.arguments, expression.site);

  // The evaluations of the callee and the arguments are unsequenced (C23 6.5p3), so we lower the callee first, then the
  // arguments left to right.
  const auto target = lower_lvalue_conversion(state, *call.callee);
  std::vector<tac::Ref> arguments;
  for (const Expression *argument : call.arguments) arguments.push_back(lower_any_expression(state, *argument));
  const auto *callee = tac::symbol_address(state.fn, target);
  if (callee && state.module_state.noreturn_functions.contains(callee->symbol))
    state.noreturn_blocks.insert(state.builder.current());
  const tac::Ref call_site = state.fn.new_call_site({arguments, {info.params, info.result, info.variadic}});
  const tac::Operation call_operation{tac::Opcode::Call};
  const auto cls = tac::promoted_class(info.result.type, state.layout());
  if (cls) return state.builder.append_instruction(call_operation, *cls, {target, call_site});
  state.builder.append_instruction({call_operation, tac::ValueClass::None, {}, {target, call_site}});
  return tac::Ref{};
}

} // namespace pepp::tc::c
