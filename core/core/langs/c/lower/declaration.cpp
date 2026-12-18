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
#include "core/langs/c/lower/expression.hpp"
#include "core/langs/c/lower/types.hpp"
#include "core/langs/c/types/layout.hpp"

namespace pepp::tc::c {

namespace {
// Returns the address of the slot of the entity's object. The alloc goes after the earlier allocs of the start block,
// where promote looks for allocs.
ssa::Ref declare_slot(FunctionState &state, EntityID entity, bts::StringID name, const ObjectLayout &layout,
                      u8 alignment) {
  const ssa::ValueClass pointer = ssa::pointer_class(state.layout()).value();
  const ssa::Ref slot = state.builder.new_tmp(pointer, name);
  const ssa::Ref size = state.builder.get_con({static_cast<i64>(layout.size)});
  const ssa::Operation alloc = ssa::Operation::alloc(std::max(layout.align, alignment));
  auto &ins = state.start->ins;
  ins.insert(ins.begin() + state.allocations, ssa::Ins{alloc, pointer, slot, {size}});
  ++state.allocations;
  state.slots.emplace(entity, slot);
  return slot;
}

// Declare the slot of a local array or record, and copy the initializer expression of a record into it. Reject any
// other initializer until item 15 lowers local initializers.
std::expected<void, Unimplemented> lower_local_alloca(FunctionState &state, const Declaration &declaration) {
  const auto layout = object_layout(declaration.type.type, state.layout());
  if (!layout) return std::unexpected(Unimplemented{declaration.name_site, "an object of a type with no layout"});
  const ssa::Ref slot = declare_slot(state, declaration.entity, state.module_state.intern_name(declaration.name),
                                     *layout, declaration.alignment);
  if (!declaration.initializer) return {};
  const auto *initializer = std::get_if<Expression>(&*declaration.initializer);
  if (!initializer || !is_record(declaration.type.type))
    return std::unexpected(Unimplemented{declaration.name_site, "an array or braced initializer"});
  return lower_record_initializer(state, *initializer, slot, declaration.type);
}

// Appends a temporary holding the address of the record to the start block. If the parameter is named, the temporary is
// its slot, with no alloc or store.
void lower_record_parameter(FunctionState &state, const Parameter &parameter) {
  const ssa::ValueClass pointer = ssa::pointer_class(state.layout()).value();
  const ssa::Ref address =
      state.builder.append_block_param(state.start, pointer, state.module_state.intern_name(parameter.name));
  if (parameter.entity) state.slots.emplace(parameter.entity, address);
}
} // namespace

void lower_parameter(FunctionState &state, const Parameter &parameter) {
  if (is_record(parameter.type.type)) return lower_record_parameter(state, parameter);
  const auto access = object_access(parameter.type.type, state.layout());
  if (!access) throw std::logic_error("lower_parameter: the parameter has no value class");
  const ssa::Ref value =
      state.builder.append_block_param(state.start, access->cls, state.module_state.intern_name(parameter.name));
  if (parameter.entity) {
    const bts::StringID slot_name = state.module_state.intern_name(parameter.name, ".addr");
    const ssa::Ref slot = declare_slot(state, parameter.entity, slot_name, access->layout, 0);
    place_store(state, value, {slot, *access, memory_flags(parameter.type.qualifiers)});
  }
}

std::expected<void, Unimplemented> lower_local_declaration(FunctionState &state, const Declaration &declaration) {
  if (is_function(declaration.type.type)) return {};
  else if (declaration.duration != StorageDuration::Automatic)
    return std::unexpected(Unimplemented{declaration.name_site, "a declaration with static storage duration"});
  else if (is_array(declaration.type.type) || is_record(declaration.type.type))
    return lower_local_alloca(state, declaration);
  const auto access = object_access(declaration.type.type, state.layout());
  if (!access) return std::unexpected(Unimplemented{declaration.name_site, "an object of a type with no value class"});
  const ssa::Ref slot = declare_slot(state, declaration.entity, state.module_state.intern_name(declaration.name),
                                     access->layout, declaration.alignment);
  const LValue object{slot, *access, memory_flags(declaration.type.qualifiers)};
  if (!declaration.initializer) place_store(state, ssa::undef, object);
  else if (const auto *initializer = std::get_if<Expression>(&*declaration.initializer)) {
    const auto value = lower_expression(state, *initializer);
    if (!value) return std::unexpected(value.error());
    place_store(state, *value, object);
  } else return std::unexpected(Unimplemented{declaration.name_site, "a braced initializer"});
  return {};
}

} // namespace pepp::tc::c
