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
#include "core/langs/c/lower/data.hpp"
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

// Stores a non-constant element of an initializer list at its offset in the object.
std::expected<void, Unimplemented> store_non_constant_element(FunctionState &state, ssa::Ref slot,
                                                              const NonConstantElement &element) {
  const ssa::Ref address = place_offset_address(state, slot, element.offset);
  if (is_record(element.type.type)) {
    const auto source = lower_record_value(state, *element.value);
    if (!source) return std::unexpected(source.error());
    return place_aggregate_copy(state, *source, address, element.type, element.value->site);
  }
  const auto access = object_access(element.type.type, state.layout());
  if (!access) throw std::logic_error("store_non_constant_element: the element has no value class");
  const auto value = lower_expression(state, *element.value);
  if (!value) return std::unexpected(value.error());
  place_store(state, *value, {address, *access, memory_flags(element.type.qualifiers)});
  return {};
}

// Initializes the object in the slot, as EmitExprAsInit does in Clang. Returns Unimplemented for a braced scalar with
// elements, and for a volatile aggregate, since a blit has no flags.
std::expected<void, Unimplemented> lower_object_initializer(FunctionState &state, ssa::Ref slot, QualifiedType type,
                                                            const Initializer &initializer, SourceSite site) {
  const auto *expression = std::get_if<Expression>(&initializer);
  if (const auto access = object_access(type.type, state.layout())) {
    const auto *list = std::get_if<InitializerList>(&initializer);
    if (list && !list->elements.empty()) return std::unexpected(Unimplemented{site, "a braced initializer"});
    // An empty initializer gives zero or a null pointer (C23 6.7.10p11).
    ssa::Ref value = ssa::zero_con;
    if (expression) {
      const auto lowered = lower_expression(state, *expression);
      if (!lowered) return std::unexpected(lowered.error());
      value = *lowered;
    }
    place_store(state, value, {slot, *access, memory_flags(type.qualifiers)});
    return {};
  } else if (expression && is_record(type.type)) return lower_record_initializer(state, *expression, slot, type);
  else if (type.qualifiers.is_volatile) return std::unexpected(Unimplemented{site, "a volatile aggregate initializer"});
  const auto image = create_initializer_image(state.module_state, type, initializer, site);
  if (!image) return std::unexpected(image.error());
  const ssa::Ref image_address = state.builder.get_con({ssa::SymbolAddress{image->symbol}});
  if (const auto copied = place_aggregate_copy(state, image_address, slot, type, site); !copied) return copied;
  // Stores run after the blit, in an order C23 6.7.10p24 leaves indeterminate.
  for (const NonConstantElement &element : image->non_constant_elements)
    if (const auto stored = store_non_constant_element(state, slot, element); !stored) return stored;
  return {};
}

std::expected<void, Unimplemented> lower_local_alloca(FunctionState &state, const Declaration &declaration) {
  const auto layout = object_layout(declaration.type.type, state.layout());
  if (!layout) return std::unexpected(Unimplemented{declaration.name_site, "an object of a type with no layout"});
  const ssa::Ref slot = declare_slot(state, declaration.entity, state.module_state.intern_name(declaration.name),
                                     *layout, declaration.alignment);
  if (!declaration.initializer) return {};
  return lower_object_initializer(state, slot, declaration.type, *declaration.initializer, declaration.name_site);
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

std::expected<ssa::Ref, Unimplemented> lower_compound_literal(FunctionState &state, const Expression &expression) {
  const auto &literal = std::get<CompoundLiteral>(expression.node);
  if (literal.duration != StorageDuration::Automatic) {
    const auto symbol = get_or_create_compound_literal_symbol(state.module_state, expression);
    if (!symbol) return std::unexpected(symbol.error());
    return state.builder.get_con({ssa::SymbolAddress{*symbol}});
  }
  const auto layout = object_layout(expression.type.type, state.layout());
  if (!layout) return std::unexpected(Unimplemented{expression.site, "an object with no size"});
  const bts::StringID name = state.module_state.module.names.intern("compoundliteral");
  const ssa::Ref slot = declare_slot(state, literal.entity, name, *layout, literal.alignment);
  const auto initialized =
      lower_object_initializer(state, slot, expression.type, *literal.initializer, expression.site);
  if (!initialized) return std::unexpected(initialized.error());
  return slot;
}

std::expected<void, Unimplemented> lower_local_declaration(FunctionState &state, const Declaration &declaration) {
  // A function or block-scope 'extern' declaration defines nothing, so each use finds the symbol through its entity.
  if (is_function(declaration.type.type) || declaration.storage == StorageClass::Extern) return {};
  else if (declaration.duration != StorageDuration::Automatic)
    return lower_static_local(state.module_state, state.function_symbol, declaration);
  else if (is_array(declaration.type.type) || is_record(declaration.type.type))
    return lower_local_alloca(state, declaration);
  const auto access = object_access(declaration.type.type, state.layout());
  if (!access) return std::unexpected(Unimplemented{declaration.name_site, "an object of a type with no value class"});
  const ssa::Ref slot = declare_slot(state, declaration.entity, state.module_state.intern_name(declaration.name),
                                     access->layout, declaration.alignment);
  if (!declaration.initializer) {
    place_store(state, ssa::undef, {slot, *access, memory_flags(declaration.type.qualifiers)});
    return {};
  }
  return lower_object_initializer(state, slot, declaration.type, *declaration.initializer, declaration.name_site);
}

} // namespace pepp::tc::c
