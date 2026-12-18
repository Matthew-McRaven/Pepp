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
#include "core/langs/c/lower/expression.hpp"
#include "core/langs/c/lower/types.hpp"

namespace pepp::tc::c {

namespace {
// Returns the address of the slot of the entity's object. Inserts the alloc after the earlier allocs of the start block,
// where promote looks for allocs.
ssa::Ref declare_slot(FunctionState &state, EntityID entity, const ObjectAccess &access, u8 alignment) {
  const ssa::ValueClass pointer = ssa::pointer_class(state.module.layout).value();
  const ssa::Ref slot = state.builder.new_tmp(pointer);
  const ssa::Ref size = state.builder.get_con({static_cast<i64>(access.layout.size)});
  const ssa::Operation alloc = ssa::Operation::alloc(std::max(access.layout.align, alignment));
  auto &ins = state.start->ins;
  ins.insert(ins.begin() + state.allocations, ssa::Ins{alloc, pointer, slot, {size}});
  ++state.allocations;
  state.slots.emplace(entity, slot);
  return slot;
}
} // namespace

std::expected<ssa::AbiParam, Unimplemented> lower_parameter(FunctionState &state, const Parameter &parameter) {
  const auto access = object_access(parameter.type.type, state.module.layout);
  if (!access) return std::unexpected(Unimplemented{parameter.site, "a parameter of a type with no value class"});
  const ssa::Ref value = state.builder.append_block_param(state.start, access->cls);
  if (parameter.entity) place_store(state, value, declare_slot(state, parameter.entity, *access, 0), *access);
  return ssa::AbiParam{abi_type(*access)};
}

std::expected<void, Unimplemented> lower_local_declaration(FunctionState &state, const Declaration &declaration) {
  if (is_function(declaration.type.type)) return {};
  else if (declaration.duration != StorageDuration::Automatic)
    return std::unexpected(Unimplemented{declaration.name_site, "a declaration with static storage duration"});
  const auto access = object_access(declaration.type.type, state.module.layout);
  if (!access) return std::unexpected(Unimplemented{declaration.name_site, "an object of a type with no value class"});
  const ssa::Ref slot = declare_slot(state, declaration.entity, *access, declaration.alignment);
  if (!declaration.initializer) place_store(state, ssa::undef, slot, *access);
  else if (const auto *initializer = std::get_if<Expression>(&*declaration.initializer)) {
    const auto value = lower_expression(state, *initializer);
    if (!value) return std::unexpected(value.error());
    place_store(state, *value, slot, *access);
  } else return std::unexpected(Unimplemented{declaration.name_site, "a braced initializer"});
  return {};
}

} // namespace pepp::tc::c
