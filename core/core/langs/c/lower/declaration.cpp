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

#include "core/langs/c/lower/declaration.hpp"
#include <algorithm>
#include <stdexcept>
#include <variant>
#include "core/langs/c/debug_info/debug_info.hpp"
#include "core/langs/c/lower/data.hpp"
#include "core/langs/c/lower/debug_location.hpp"
#include "core/langs/c/lower/expression.hpp"
#include "core/langs/c/lower/types.hpp"
#include "core/langs/c/lower/variably_modified_type.hpp"
#include "core/langs/c/types/layout.hpp"

namespace pepp::tc::c {

namespace {
// Returns the address of a new slot for the entity's object.
tac::Ref declare_slot(FunctionState &state, EntityID entity, bts::StringID name, const ObjectLayout &layout,
                      u32 alignment) {
  const StackSlot slot = create_slot(state, name, layout, alignment);
  state.object_slots.emplace(entity, slot);
  return slot.address;
}

// Stores a non-constant element of an initializer list at its offset in the object.
void store_non_constant_element(FunctionState &state, tac::Ref slot, const NonConstantElement &element) {
  const tac::Ref address = append_offset_address(state, slot, element.offset);
  if (is_record(element.type.type)) return lower_record_initializer(state, *element.value, address, element.type);
  const auto access = object_access(element.type.type, state.layout());
  if (!access) throw std::logic_error("store_non_constant_element: the element has no value class");
  const auto value = lower_expression(state, *element.value);
  append_store(state, value, {address, *access, memory_flags(element.type.qualifiers), element.bit_field_accesses});
}

void lower_object_initializer(FunctionState &state, tac::Ref slot, QualifiedType type, const Initializer &initializer,
                              SourceSite site) {
  const auto *expression = std::get_if<Expression>(&initializer);
  if (const auto access = object_access(type.type, state.layout())) {
    const auto *list = std::get_if<InitializerList>(&initializer);
    if (list && !list->elements.empty())
      throw std::logic_error("lower_object_initializer: the initializer of a scalar is a nonempty list");
    // An empty initializer gives zero or a null pointer (C23 6.7.10p11).
    const tac::Ref value = expression ? lower_expression(state, *expression) : tac::zero_con;
    append_store(state, value, {slot, *access, memory_flags(type.qualifiers)});
    return;
  } else if (expression && is_record(type.type)) return lower_record_initializer(state, *expression, slot, type);
  const auto global = create_unnamed_global(state.module_state, type, initializer, site);
  const tac::Ref image = symbol_address(state, global.symbol);
  if (global.non_constant_elements.empty()) return append_aggregate_copy(state, image, slot, type, site);
  // Write a volatile object once, after collecting its elements in a temporary.
  const bool is_volatile = is_volatile_object(type);
  const tac::Ref target = is_volatile ? create_temporary(state, type.type) : slot;
  append_aggregate_copy(state, image, target, state.module_state.ctx.types().unqualified(type), site);
  // Stores run after the copy, in an order C23 6.7.10p24 leaves indeterminate.
  for (const NonConstantElement &element : global.non_constant_elements)
    store_non_constant_element(state, target, element);
  if (is_volatile) append_aggregate_copy(state, target, slot, type, site);
}

void lower_local_alloca(FunctionState &state, const Declaration &declaration) {
  const auto layout = complete_object_layout(declaration.type.type, state.layout());
  const tac::Ref slot = declare_slot(state, declaration.entity, state.module_state.intern_name(declaration.name),
                                     layout, declaration.alignment);
  if (declaration.initializer)
    lower_object_initializer(state, slot, declaration.type, *declaration.initializer, declaration.name_site);
  if (state.module_state.debug_info) state.module_state.debug_info->append_local(declaration);
}

// Appends a temporary holding the address of the record to the entry block, and gives a named parameter a slot.
void lower_record_parameter(FunctionState &state, const Parameter &parameter) {
  const tac::ValueClass pointer = tac::pointer_class(state.layout()).value();
  const tac::Ref address =
      state.builder.append_block_param(state.entry, pointer, state.module_state.intern_name(parameter.name));
  if (parameter.entity) {
    const bts::StringID slot_name = state.module_state.intern_name(parameter.name, ".addr");
    state.object_slots.emplace(parameter.entity,
                               align_record(state, slot_name, address, parameter.type.type, parameter.site));
  }
}
} // namespace

void lower_parameter(FunctionState &state, const Parameter &parameter) {
  const ApplyDebugLocation location(state, parameter.site);
  if (is_record(parameter.type.type)) return lower_record_parameter(state, parameter);
  const auto access = object_access(parameter.type.type, state.layout());
  if (!access) throw std::logic_error("lower_parameter: the parameter has no value class");
  const tac::Ref value =
      state.builder.append_block_param(state.entry, access->cls, state.module_state.intern_name(parameter.name));
  if (parameter.entity) {
    const bts::StringID slot_name = state.module_state.intern_name(parameter.name, ".addr");
    const tac::Ref slot = declare_slot(state, parameter.entity, slot_name, access->layout, 0);
    append_store(state, value, {slot, *access, memory_flags(parameter.type.qualifiers)});
  }
}

void lower_parameter_type(FunctionState &state, const Parameter &parameter) {
  const ApplyDebugLocation location(state, parameter.site);
  // The replaced array type adds its own size to those of the pointer type.
  const TypeRef type = parameter.variable_length_array ? parameter.variable_length_array : parameter.type.type;
  lower_variably_modified_type(state, type, parameter.typeof_operand);
}

StackSlot create_slot(FunctionState &state, bts::StringID name, const ObjectLayout &layout, u32 alignment) {
  const tac::ValueClass pointer = tac::pointer_class(state.layout()).value();
  alignment = std::max(layout.align, alignment);
  // C23 6.2.8p3 lets us choose the storage durations supporting an alignment above max_align. For automatic objects, we
  // round an address up, since aligning the stack pointer needs a frame pointer.
  const u32 memory_alignment = std::min<u32>(alignment, state.layout().max_align);
  const u32 padding = alignment - memory_alignment;
  tac::Ins alloc = state.builder.new_alloc(pointer, layout.size + padding, memory_alignment, name);
  alloc.set_location(state.builder.current_location());
  state.allocs.push_back(alloc);
  if (padding == 0) return {.address = alloc.to, .memory = alloc.to};

  // A jump may skip the declaration, so round in the entry block, on the prologue's line.
  auto rounding = create_align_up(state, alloc.to, alignment);
  if (alloc.location())
    for (tac::Ins &instruction : rounding)
      instruction.set_location(
          state.fn.get_location(state.fn.locations[tac::Function::prologue_location.value].source));
  state.roundings.push_back(rounding);
  return {.address = rounding.back().to, .memory = alloc.to, .alignment = alignment};
}

tac::Ref create_temporary(FunctionState &state, TypeRef type) {
  const bts::StringID name = state.module_state.module.names.intern("tmp");
  return create_slot(state, name, complete_object_layout(type, state.layout()), 0).address;
}

StackSlot align_record(FunctionState &state, bts::StringID name, tac::Ref address, TypeRef type, SourceSite site) {
  const auto layout = complete_object_layout(type, state.layout());
  if (layout.align <= state.layout().max_align) return {.address = address, .memory = address};
  const StackSlot slot = create_slot(state, name, layout, 0);
  append_aggregate_copy(state, address, slot.address, {type}, site);
  return slot;
}

tac::Ref lower_compound_literal(FunctionState &state, const Expression &expression) {
  const auto &literal = std::get<CompoundLiteral>(expression.node);
  lower_variably_modified_type(state, expression.type.type, literal.typeof_operand);
  if (literal.duration != StorageDuration::Automatic)
    return symbol_address(state, get_or_create_compound_literal_symbol(state.module_state, expression));
  const auto layout = complete_object_layout(expression.type.type, state.layout());
  const bts::StringID name = state.module_state.module.names.intern("compoundliteral");
  const tac::Ref slot = declare_slot(state, literal.entity, name, layout, literal.alignment);
  lower_object_initializer(state, slot, expression.type, *literal.initializer, expression.site);
  return slot;
}

void lower_local_declaration(FunctionState &state, const Declaration &declaration) {
  const ApplyDebugLocation location(state, declaration.name_site);
  // A function or block-scope 'extern' declaration defines nothing, so each use finds the symbol through its entity.
  if (is_function(declaration.type.type) || declaration.storage == StorageClass::Extern) return;
  // Lowering the initializer evaluates the sizes of an inferred type.
  if (!declaration.has_inferred_type) lower_variably_modified_type(state, declaration.type.type);
  if (declaration.duration != StorageDuration::Automatic)
    return lower_static_local(state.module_state, state.fn.name, declaration);
  else if (!is_array(declaration.type.type) && !is_record(declaration.type.type) &&
           !object_access(declaration.type.type, state.layout()))
    throw LowerError{LowerErrorCode::ObjectWithoutValueClass, declaration.name_site};
  lower_local_alloca(state, declaration);
}

} // namespace pepp::tc::c
