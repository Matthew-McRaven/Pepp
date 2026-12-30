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

#include "core/langs/c/lower/data.hpp"
#include <algorithm>
#include <array>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>
#include "core/compile/ir_tac/data.hpp"
#include "core/compile/ir_tac/data_type.hpp"
#include "core/langs/c/ast/constant_expression.hpp"
#include "core/langs/c/ast/constant_initializer.hpp"
#include "core/langs/c/ast/initializer.hpp"
#include "core/langs/c/debug_info/debug_info.hpp"
#include "core/langs/c/lower/types.hpp"
#include "core/langs/c/types/arithmetic.hpp"
#include "core/langs/c/types/integer_value.hpp"
#include "core/langs/c/types/layout.hpp"
#include "core/langs/c/types/type_table.hpp"
#include "core/math/bitmanip/mask.hpp"

namespace pepp::tc::c {

namespace {

// The items of one object, in increasing offset order.
struct DataItems {
  std::vector<tac::DataItem> items;
  // The byte offset just past the last item.
  u64 end = 0;
  // Receives each non-constant element, whose bits stay zero in the items. If null, such an element is an error.
  std::vector<NonConstantElement> *non_constant = nullptr;
};

// Returns true if the error code reports a non-constant expression.
bool is_not_constant(ConstantErrorCode code) {
  return code == ConstantErrorCode::NotConstant || code == ConstantErrorCode::NotConstantInitializer;
}

// Appends zeros, merging them into a final run of zeros.
void append_zeros(DataItems &data, u64 count) {
  if (count == 0) return;
  else if (!data.items.empty() && std::holds_alternative<tac::DataZeros>(data.items.back()))
    std::get<tac::DataZeros>(data.items.back()).count += count;
  else data.items.push_back(tac::DataZeros{count});
  data.end += count;
}

// Appends an item at a byte offset, zero-filling the gap before it. Callers must pass an offset no less than the end of
// the last item.
void append_item(DataItems &data, u64 offset, tac::DataItem item, u64 size) {
  if (offset < data.end) throw std::logic_error("lower_data_definition: an initializer overlaps an earlier one");
  append_zeros(data, offset - data.end);
  data.items.push_back(std::move(item));
  data.end = offset + size;
}

// Returns the symbol of an address constant's base entity, or the zero ID if the entity has none yet.
bts::StringID entity_symbol(ModuleState &state, EntityID entity) {
  const auto found = state.declarations.find(entity);
  if (found == state.declarations.end()) {
    const auto known = state.symbols.find(entity);
    return known == state.symbols.end() ? bts::StringID{} : known->second;
  }
  const Declaration &declaration = *found->second;
  if (const auto *function = get_as<FunctionType>(declaration.type.type))
    return state.get_or_create_function_symbol(entity, declaration.name, *function);
  else return state.get_or_create_object_symbol(entity, declaration.name);
}

// Returns the address constant, or nullopt if the expression is not constant.
std::optional<AddressConstant> address_constant(const Expression &expression, const DataLayout &layout) {
  const auto address = evaluate_address_constant(expression, layout);
  if (address) return *address;
  else if (is_not_constant(address.error().code)) return std::nullopt;
  else throw LowerError{LowerErrorCode::NotConstantInitializer, address.error().site};
}

// Returns the value of a pointer or nullptr_t converted to _Bool, or nullopt if the pointer is not constant. The
// address of an object or function compares unequal to a null pointer (C23 6.3.2.3p3).
std::optional<tac::DataValue> bool_value(const Expression &pointer, tac::DataType type, const DataLayout &layout) {
  const auto address = address_constant(pointer, layout);
  if (!address) return std::nullopt;
  const bool has_base = !std::holds_alternative<std::monostate>(address->base);
  return tac::DataValue{type, {i64{has_base || address->offset != 0}}};
}

// Returns the value of a pointer or nullptr_t object, which is the address of the base's symbol plus the constant's
// offset, or the offset alone without a base. The base is an entity, a string literal or a compound literal. Returns
// nullopt if the expression is not constant.
std::optional<tac::DataValue> pointer_value(ModuleState &state, const Expression &expression, tac::DataType type) {
  const auto address = address_constant(expression, state.ctx.layout());
  if (!address) return std::nullopt;
  const i64 offset = static_cast<i64>(address->offset);
  if (std::holds_alternative<std::monostate>(address->base)) return tac::DataValue{type, {offset}};
  else if (const auto *entity = std::get_if<EntityID>(&address->base)) {
    const bts::StringID symbol = entity_symbol(state, *entity);
    if (!symbol) throw LowerError{LowerErrorCode::UndeclaredEntity, expression.site};
    return tac::DataValue{type, {tac::SymbolAddress{symbol, offset}}};
  } else if (const auto *base = std::get_if<const Expression *>(&address->base)) {
    if (const auto *literal = std::get_if<StringLiteral>(&(*base)->node))
      return tac::DataValue{type, {tac::SymbolAddress{get_or_create_string_symbol(state, *literal), offset}}};
    return tac::DataValue{type, {tac::SymbolAddress{get_or_create_compound_literal_symbol(state, **base), offset}}};
  } else throw std::logic_error("pointer_value: the address constant has an unknown base");
}

// Returns the value of an integer object, or nullopt if the expression is not constant.
std::optional<tac::DataValue> integer_data_value(const Expression &expression, tac::DataType type,
                                                 const DataLayout &layout) {
  const auto value = evaluate_arithmetic_constant(expression, layout);
  if (!value && is_not_constant(value.error().code)) return std::nullopt;
  else if (!value) throw LowerError{LowerErrorCode::NotConstantInitializer, value.error().site};
  const auto *integer = std::get_if<IntegerValue>(&*value);
  if (!integer) throw LowerError{LowerErrorCode::FloatingInitializer, expression.site};
  const auto traits = integer_traits(integer->type);
  return tac::DataValue{type, {traits && traits->is_signed ? as_signed(*integer) : static_cast<i64>(integer->bits)}};
}

// Returns the value of a scalar object, or nullopt if the expression is not constant.
std::optional<tac::DataValue> scalar_value(ModuleState &state, const Expression &expression, TypeRef type, u64 size) {
  const tac::DataType data_type{tac::Encoding::Bits, static_cast<u8>(8 * size)};
  if (is_pointer(type) || is_nullptr_t(type)) return pointer_value(state, expression, data_type);
  else if (const auto *pointer = converted_pointer_or_nullptr(expression))
    return bool_value(*pointer, data_type, state.ctx.layout());
  else return integer_data_value(expression, data_type, state.ctx.layout());
}

// Returns the site of an initializer expression, or the fallback for a list.
SourceSite initializer_site(const Initializer &initializer, SourceSite fallback) {
  const auto *expression = std::get_if<Expression>(&initializer);
  return expression ? expression->site : fallback;
}

// Appends the bytes of a string literal or #embed run at the offset, truncated to the capacity of the array.
void append_bytes(ModuleState &state, DataItems &data, u64 offset, std::string_view bytes, u64 capacity) {
  const std::string_view held = bytes.substr(0, std::min<u64>(bytes.size(), capacity));
  if (!held.empty()) append_item(data, offset, tac::DataString{state.module.names.intern(held)}, held.size());
}

void append_object(ModuleState &state, DataItems &data, u64 offset, QualifiedType type, const Initializer &initializer,
                   SourceSite site);

// Appends one element of the type per byte of an #embed run, starting at the offset.
void append_run(ModuleState &state, DataItems &data, u64 offset, QualifiedType element, const Expression &run) {
  const std::string_view bytes = std::get<EmbedExpression>(run.node).bytes;
  const u64 element_size = complete_object_layout(element.type, state.ctx.layout()).size;
  if (element_size == 1) return append_bytes(state, data, offset, bytes, bytes.size());
  for (std::size_t i = 0; i < bytes.size(); ++i)
    append_object(state, data, offset + i * element_size, element, embedded_byte(run, i), run.site);
}

// Appends the elements of an array's initializer list. An #embed element covers one subscript per byte.
void append_array(ModuleState &state, DataItems &data, u64 offset, const ArrayType &array, const InitializerList &list,
                  SourceSite site) {
  const u64 element_size = complete_object_layout(array.element.type, state.ctx.layout()).size;
  for (const InitializerElement &element : list.elements) {
    const u64 element_offset = offset + element.index * element_size;
    const auto *expression = std::get_if<Expression>(&element.value);
    if (expression && std::holds_alternative<EmbedExpression>(expression->node))
      append_run(state, data, element_offset, array.element, *expression);
    else
      append_object(state, data, element_offset, array.element, element.value, initializer_site(element.value, site));
  }
}

// Appends a bit-field's constant at a bit offset in the object, merging it into a byte shared with an earlier one.
void append_bits(DataItems &data, u64 start, u64 width, u64 value, const DataLayout &layout) {
  const tac::DataType byte_type{tac::Encoding::Bits, 8};
  const u64 end = start + width;
  for (u64 offset = start / 8; 8 * offset < end; ++offset) {
    const u64 first = std::max(start, 8 * offset);
    const u64 count = std::min(end, 8 * offset + 8) - first;
    const u64 piece =
        (value >> bit_position(first - start, count, width, layout)) & bits::mask_bits(static_cast<u8>(count));
    const auto byte = static_cast<i64>(piece << bit_position(first - 8 * offset, count, 8, layout));
    if (offset < data.end) std::get<i64>(std::get<tac::DataValue>(data.items.back()).value.value) |= byte;
    else append_item(data, offset, tac::DataValue{byte_type, {byte}}, 1);
  }
}

// Appends a bit-field's initializer, given the offset of its record in the object.
void append_bit_field(ModuleState &state, DataItems &data, u64 offset, const Member &member,
                      const Initializer &initializer, SourceSite site) {
  const DataLayout &layout = state.ctx.layout();
  const auto *expression = std::get_if<Expression>(&initializer);
  // An empty list leaves a scalar zero (C23 6.7.10p11).
  if (!expression) return;
  const u64 declared_size = complete_object_layout(member.type.type, layout).size;
  const auto value = scalar_value(state, *expression, member.type.type, declared_size);
  if (value) {
    const u64 constant = static_cast<u64>(std::get<i64>(value->value.value));
    return append_bits(data, 8 * offset + data_bit_offset(member), *member.width, constant, layout);
  } else if (!data.non_constant) throw LowerError{LowerErrorCode::NotConstantInitializer, site};
  const auto accesses = bit_field_accesses(member, layout);
  if (accesses.empty()) throw LowerError{LowerErrorCode::InitializerWithoutValueClass, site};
  data.non_constant->push_back({offset + accesses.front().storage_offset, expression, member.type, accesses});
}

// Appends the elements of a structure's or union's initializer list, each in its member's place.
void append_record(ModuleState &state, DataItems &data, u64 offset, const RecordType &record,
                   const InitializerList &list, SourceSite site) {
  for (const InitializerElement &element : list.elements) {
    const Member &member = record.members()[element.index];
    const SourceSite element_site = initializer_site(element.value, site);
    if (member.width) append_bit_field(state, data, offset, member, element.value, element_site);
    else append_object(state, data, offset + member.offset, member.type, element.value, element_site);
  }
}

// Appends the items of a subobject at the offset. Omitted subobjects stay zero (C23 6.7.10p20).
void append_object(ModuleState &state, DataItems &data, u64 offset, QualifiedType type, const Initializer &initializer,
                   SourceSite site) {
  const auto *list = std::get_if<InitializerList>(&initializer);
  const auto *expression = std::get_if<Expression>(&initializer);
  if (const auto *array = get_as<ArrayType>(type.type)) {
    const auto *literal = expression ? std::get_if<StringLiteral>(&expression->node) : nullptr;
    if (list) return append_array(state, data, offset, *array, *list, site);
    else if (literal) {
      append_bytes(state, data, offset, literal->bytes, complete_object_layout(type.type, state.ctx.layout()).size);
      return;
    } else throw std::logic_error("append_object: the initializer of an array is neither a list nor a string literal");
  } else if (const auto *record = get_as<RecordType>(type.type)) {
    if (list) return append_record(state, data, offset, *record, *list, site);
    // A structure or union constant holds an initializer of its own (C23 6.6p13).
    else if (const auto constant = named_constant_initializer(*expression))
      return append_object(state, data, offset, type, **constant, site);
    else if (!data.non_constant) throw std::logic_error("append_object: the initializer of a record is not constant");
    else data.non_constant->push_back({offset, expression, type});
    return;
  }
  // An empty list leaves a scalar zero (C23 6.7.10p11).
  else if (list)
    return;
  const u64 size = complete_object_layout(type.type, state.ctx.layout()).size;
  const auto value = scalar_value(state, *expression, type.type, size);
  if (value) append_item(data, offset, *value, size);
  else if (!data.non_constant) throw LowerError{LowerErrorCode::NotConstantInitializer, site};
  else if (!value_class_of(type.type, state.ctx.layout()))
    throw LowerError{LowerErrorCode::InitializerWithoutValueClass, site};
  else data.non_constant->push_back({offset, expression, type});
}

struct DefinitionItems {
  std::span<tac::DataItem> items;
  ObjectLayout layout;
};

// Returns the object's layout and items, zeros included. Appends each non-constant element to the vector, if not null.
DefinitionItems create_definition_items(ModuleState &state, QualifiedType type, const Initializer *initializer,
                                        SourceSite site, std::vector<NonConstantElement> *non_constant) {
  const auto layout = complete_object_layout(type.type, state.ctx.layout());
  DataItems data{.non_constant = non_constant};
  if (initializer) append_object(state, data, 0, type, *initializer, site);
  append_zeros(data, layout.size - data.end);
  return DefinitionItems{state.module.arena.copy_array<tac::DataItem>(data.items), layout};
}

tac::StorageDuration data_duration(StorageDuration duration) {
  return duration == StorageDuration::Thread ? tac::StorageDuration::Thread : tac::StorageDuration::Static;
}

// An array's qualifiers are on its element type (C23 6.2.5p31).
bool is_const_object(QualifiedType type) { return strip_array_types(type).qualifiers.is_const; }

// Appends a definition of the declared object under the symbol and linkage.
void define_object(ModuleState &state, const Declaration &declaration, bts::StringID symbol, tac::Linkage linkage) {
  const auto definition_items =
      create_definition_items(state, declaration.type, declaration.initializer ? &*declaration.initializer : nullptr,
                              declaration.name_site, nullptr);
  state.module.data.push_back({.name = symbol,
                               .linkage = linkage,
                               .duration = data_duration(declaration.duration),
                               .constant = is_const_object(declaration.type),
                               .alignment = std::max(definition_items.layout.align, declaration.alignment),
                               .items = definition_items.items});
}

} // namespace

bts::StringID get_or_create_string_symbol(ModuleState &module_state, const StringLiteral &literal) {
  tac::Module &module = module_state.module;
  const u32 alignment = complete_object_layout(literal.unit, module_state.ctx.layout()).align;
  const bts::StringID bytes = module.names.intern(literal.bytes);
  const auto [entry, inserted] = module_state.string_symbols.try_emplace(std::pair{bytes, alignment});
  if (!inserted) return entry->second;
  entry->second = module_state.unique_symbol(".str");
  const std::array items{tac::DataItem{tac::DataString{bytes}}};
  module.data.push_back({.name = entry->second,
                         .linkage = tac::Linkage::Internal,
                         .constant = true,
                         .alignment = alignment,
                         .items = module.arena.copy_array<tac::DataItem>(items)});
  return entry->second;
}

UnnamedGlobal create_unnamed_global(ModuleState &module_state, QualifiedType type, const Initializer &initializer,
                                    SourceSite site) {
  UnnamedGlobal global;
  const auto definition_items =
      create_definition_items(module_state, type, &initializer, site, &global.non_constant_elements);
  tac::Module &module = module_state.module;
  global.symbol = module_state.unique_symbol(".const");
  module.data.push_back({.name = global.symbol,
                         .linkage = tac::Linkage::Internal,
                         .constant = true,
                         .alignment = std::min<u32>(definition_items.layout.align, module.subtarget.layout.max_align),
                         .items = definition_items.items});
  return global;
}

bts::StringID get_or_create_compound_literal_symbol(ModuleState &module_state, const Expression &expression) {
  const auto &literal = std::get<CompoundLiteral>(expression.node);
  if (const auto found = module_state.symbols.find(literal.entity); found != module_state.symbols.end())
    return found->second;
  const auto definition_items =
      create_definition_items(module_state, expression.type, literal.initializer, expression.site, nullptr);
  tac::Module &module = module_state.module;
  const bts::StringID symbol = module_state.unique_symbol(".compoundliteral");
  module.data.push_back({.name = symbol,
                         .linkage = tac::Linkage::Internal,
                         .duration = data_duration(literal.duration),
                         .constant = is_const_object(expression.type),
                         .alignment = std::max(definition_items.layout.align, literal.alignment),
                         .items = definition_items.items});
  module_state.symbols.emplace(literal.entity, symbol);
  return symbol;
}

void lower_data_definition(ModuleState &module_state, const Declaration &declaration) {
  const bts::StringID symbol = module_state.get_or_create_object_symbol(declaration.entity, declaration.name);
  define_object(module_state, declaration, symbol, definition_linkage(declaration));
  if (module_state.debug_info)
    module_state.debug_info->append_global_variable(declaration, module_state.module.names.text(symbol));
}

void lower_static_local(ModuleState &module_state, bts::StringID function, const Declaration &declaration) {
  tac::Module &module = module_state.module;
  const std::string base = std::string(module.names.text(function)) + "." +
                           std::string(module_state.ctx.idents().text(declaration.name));
  const bts::StringID symbol = module_state.unique_symbol(base);
  // Registers the symbol first, so the initializer can take the address of the object.
  module_state.symbols.emplace(declaration.entity, symbol);
  define_object(module_state, declaration, symbol, tac::Linkage::Internal);
  if (module_state.debug_info) module_state.debug_info->append_static_local(declaration, module.names.text(symbol));
}

} // namespace pepp::tc::c
