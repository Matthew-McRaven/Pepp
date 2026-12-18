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
#include <string_view>
#include <variant>
#include <vector>
#include "core/langs/c/lower/expression.hpp"
#include "core/langs/c/lower/types.hpp"

namespace pepp::tc::c {

std::expected<ssa::Ref, Unimplemented> lower_call(FunctionState &state, const Expression &expression,
                                                  const CallExpression &call) {
  const FunctionType &type = *pointee_function_of(call.callee->type.type);
  if (type.prototype != Prototype::Fixed)
    return std::unexpected(Unimplemented{expression.site, "a call of a function with no fixed prototype"});
  auto info = arrange_free_function_type(type, state.layout());
  if (!info) {
    const std::string_view construct = "a call of a function with a parameter or result of a type with no value class";
    return std::unexpected(Unimplemented{expression.site, construct});
  }

  // The evaluations of the callee and the arguments are unsequenced (C23 6.5p3), so we lower the callee first, then the
  // arguments left to right.
  const auto target = lower_operand(state, *call.callee);
  if (!target) return target;
  std::vector<ssa::Ref> arguments;
  for (const Expression *argument : call.arguments) {
    const auto value = lower_operand(state, *argument);
    if (!value) return value;
    arguments.push_back(*value);
  }
  const ssa::Ref call_site = state.builder.new_call_site({arguments, {info->params, info->result}});
  const ssa::Operation call_operation{ssa::Op::Call};
  const auto cls = ssa::promoted_class(info->result.type, state.layout());
  if (cls) return state.builder.place(call_operation, *cls, {*target, call_site});
  // An instruction with no result carries I16 (Ins::cls).
  state.builder.place({call_operation, ssa::ValueClass::I16, {}, {*target, call_site}});
  return ssa::Ref{};
}

} // namespace pepp::tc::c
