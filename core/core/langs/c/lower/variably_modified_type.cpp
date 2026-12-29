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
#include "core/langs/c/lower/variably_modified_type.hpp"
#include <stdexcept>
#include "core/langs/c/lower/debug_location.hpp"
#include "core/langs/c/lower/declaration.hpp"
#include "core/langs/c/lower/expression.hpp"
#include "core/langs/c/lower/types.hpp"
#include "core/langs/c/types/layout.hpp"

namespace pepp::tc::c {

namespace {
// Returns the lvalue of the slot holding a size expression's value. The first call evaluates the expression.
LValue lower_size_expression(FunctionState &state, const Expression &size) {
  const auto access = object_access(size.type.type, state.layout());
  if (!access) throw std::logic_error("lower_size_expression: size_t has no value class");
  if (const auto slot = state.size_slots.find(&size); slot != state.size_slots.end())
    return LValue{slot->second, *access, {}};
  const ApplyDebugLocation location(state, size.site);
  const tac::Ref value = lower_expression(state, size);
  const bts::StringID name = state.module_state.module.names.intern("__vla_expr");
  const LValue slot{create_slot(state, name, access->layout, 0), *access, {}};
  append_store(state, value, slot);
  state.size_slots.emplace(&size, slot.address);
  return slot;
}

// Returns the element count as a size_t.
tac::Ref lower_element_count(FunctionState &state, const ArrayType &array) {
  if (array.count) return state.fn.get_con({static_cast<i64>(*array.count)});
  else if (!array.size_expression) throw std::logic_error("lower_element_count: the array has no size");
  else return append_load(state, lower_size_expression(state, *array.size_expression));
}
} // namespace

void lower_variably_modified_type(FunctionState &state, TypeRef type, const Expression *typeof_operand) {
  if (typeof_operand) lower_any_expression(state, *typeof_operand);
  if (!is_variably_modified(type)) return;
  else if (const auto *pointee = pointee_of(type)) return lower_variably_modified_type(state, pointee->type);
  else if (const auto *function = std::get_if<const FunctionType *>(&type))
    return lower_variably_modified_type(state, (*function)->result);
  const ArrayType &array = *std::get<const ArrayType *>(type);
  if (array.size_expression) lower_size_expression(state, *array.size_expression);
  lower_variably_modified_type(state, array.element.type);
}

tac::Ref lower_type_size(FunctionState &state, TypeRef type) {
  if (const auto layout = object_layout(type, state.layout()))
    return state.fn.get_con({static_cast<i64>(layout->size)});
  // A complete object type without a layout is a variable length array.
  const ArrayType &array = *std::get<const ArrayType *>(type);
  const tac::Ref count = lower_element_count(state, array);
  const tac::Ref element_size = lower_type_size(state, array.element.type);
  if (tac::integer_constant(state.fn, element_size) == 1) return count;
  const auto cls = tac::integer_class(state.layout(), state.layout().size_type).value();
  // Put a constant operand second, as canonicalize_constants() does.
  if (array.count) return state.builder.append_instruction(tac::Opcode::Mul, cls, {element_size, count});
  else return state.builder.append_instruction(tac::Opcode::Mul, cls, {count, element_size});
}

tac::Ref lower_variable_sizeof(FunctionState &state, const SizeofAlignofExpression &expression) {
  const TypeRef type = expression.operand_type.type;
  if (expression.operand) lower_any_expression(state, *expression.operand);
  lower_variably_modified_type(state, type, expression.typeof_operand);
  return lower_type_size(state, type);
}

} // namespace pepp::tc::c
