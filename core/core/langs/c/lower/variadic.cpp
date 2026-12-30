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

#include "core/langs/c/lower/variadic.hpp"
#include <algorithm>
#include "core/langs/c/lower/expression.hpp"
#include "core/langs/c/lower/types.hpp"
#include "core/langs/c/lower/variably_modified_type.hpp"
#include "core/langs/c/types/layout.hpp"
#include "core/math/bitmanip/log2.hpp"

namespace pepp::tc::c {

namespace {
// Returns the Ref of an address rounded up to an alignment.
tac::Ref append_align_up(FunctionState &state, tac::Ref address, u32 alignment) {
  const auto rounding = create_align_up(state, address, alignment);
  for (const tac::Ins &instruction : rounding) state.builder.append_instruction(instruction);
  return rounding.back().to;
}
} // namespace

tac::Ref lower_va_start(FunctionState &state, const VaStartExpression &start) {
  const tac::Ref list = lower_lvalue(state, *start.list).address;
  state.builder.append_instruction({tac::Operation{tac::Opcode::Vastart}, tac::ValueClass::None, {}, {list}});
  return {};
}

tac::Ref lower_va_arg(FunctionState &state, const Expression &expression, const VaArgExpression &fetch) {
  const TypeRef type = expression.type.type;
  const auto argument = object_layout(type, state.layout());
  if (!argument) throw unimplemented(expression);
  lower_variably_modified_type(state, type, fetch.typeof_operand);
  const PrimitiveSpec pointer = state.layout().ptr_t;
  const bool by_reference = state.layout().passes_by_reference(*argument);
  const ObjectLayout passed = by_reference ? ObjectLayout{pointer.size, pointer.align} : *argument;

  const LValue list = lower_lvalue(state, *fetch.list);
  const tac::Ref next = append_load(state, list);
  // Step through the arguments as Vastart lays them out.
  const u32 alignment = std::min<u32>(passed.align, state.layout().max_align);
  const tac::Ref slot = alignment > pointer.size ? append_align_up(state, next, alignment) : next;
  append_store(state, append_offset_address(state, slot, bits::align_up(passed.size, pointer.size)), list);
  const auto pointer_class = tac::pointer_class(state.layout()).value();
  const tac::Ref address =
      by_reference ? state.builder.append_instruction(tac::Opcode::Load, pointer_class, {slot}) : slot;
  if (is_record(type)) return address;

  const auto cls = value_class_of(type, state.layout());
  if (!cls) throw unimplemented(expression);
  // The caller fills the whole slot, so load a value of the class even for a narrow type (e.g., _BitInt(8)).
  return state.builder.append_instruction(tac::Opcode::Load, *cls, {address});
}

tac::Ref lower_va_end(FunctionState &state, const VaEndExpression &end) {
  lower_lvalue(state, *end.list);
  return {};
}

tac::Ref lower_va_copy(FunctionState &state, const VaCopyExpression &copy) {
  const LValue destination = lower_lvalue(state, *copy.destination);
  append_store(state, lower_expression(state, *copy.source), destination);
  return {};
}

} // namespace pepp::tc::c
