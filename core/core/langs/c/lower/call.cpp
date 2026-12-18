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
#include <optional>
#include <string_view>
#include <variant>
#include <vector>
#include "core/compile/ssa/constant.hpp"
#include "core/langs/c/lower/expression.hpp"
#include "core/langs/c/lower/types.hpp"

namespace pepp::tc::c {

namespace {
// A function designated by name in a callee.
struct DirectCallee {
  bts::StringID symbol;
  const FunctionType &type;
};

// Returns the function designated by name in the callee, or nullopt for any other callee. Looks through the conversion
// of the designator to a pointer (C23 6.3.2.1p4).
std::optional<DirectCallee> direct_callee(const ModuleState &module_state, const Expression &callee) {
  const auto *decay = std::get_if<Conversion>(&ignore_parens(callee).node);
  if (!decay || decay->kind != ConversionKind::Decay) return std::nullopt;
  const Expression &designator = ignore_parens(*decay->operand);
  const auto *reference = std::get_if<IdentifierReference>(&designator.node);
  if (!reference) return std::nullopt;
  const auto symbol = module_state.symbols.find(reference->entity);
  if (symbol == module_state.symbols.end()) return std::nullopt;
  return DirectCallee{symbol->second, *std::get<const FunctionType *>(designator.type.type)};
}
} // namespace

std::expected<ssa::Ref, Unimplemented> lower_call(FunctionState &state, const Expression &expression,
                                                  const CallExpression &call) {
  const auto callee = direct_callee(state.module_state, *call.callee);
  if (!callee) return std::unexpected(Unimplemented{expression.site, "a call through a pointer"});
  else if (callee->type.prototype != Prototype::Fixed)
    return std::unexpected(Unimplemented{expression.site, "a call of a function with no fixed prototype"});
  auto info = arrange_free_function_type(callee->type, state.layout());
  if (!info) {
    const std::string_view construct = "a call of a function with a parameter or result of a type with no value class";
    return std::unexpected(Unimplemented{expression.site, construct});
  }

  // The evaluations of the arguments are unsequenced (C23 6.5p3), so we lower them left to right.
  std::vector<ssa::Ref> arguments;
  for (const Expression *argument : call.arguments) {
    const auto value = lower_operand(state, *argument);
    if (!value) return value;
    arguments.push_back(*value);
  }
  const ssa::Ref target = state.builder.get_con({ssa::SymbolAddress{callee->symbol}});
  const ssa::Ref call_site = state.builder.new_call_site({arguments, {info->params, info->result}});
  const ssa::Operation call_operation{ssa::Op::Call};
  const auto cls = ssa::promoted_class(info->result.type, state.layout());
  if (cls) return state.builder.place(call_operation, *cls, {target, call_site});
  // An instruction with no result carries I16 (Ins::cls).
  state.builder.place({call_operation, ssa::ValueClass::I16, {}, {target, call_site}});
  return ssa::Ref{};
}

} // namespace pepp::tc::c
