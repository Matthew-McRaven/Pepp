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
#include "core/compile/ssa/data.hpp"
#include "core/compile/ssa/data_type.hpp"
#include "core/compile/ssa/verifier.hpp"
#include "core/langs/c/ast/constant_expression.hpp"
#include "core/langs/c/ast/constant_initializer.hpp"
#include "core/langs/c/ast/initializer.hpp"
#include "core/langs/c/lower/types.hpp"
#include "core/langs/c/types/arithmetic.hpp"
#include "core/langs/c/types/integer_value.hpp"
#include "core/langs/c/types/layout.hpp"
#include "core/langs/c/types/type_info.hpp"

namespace pepp::tc::c {

namespace {

// The items of one object, in increasing offset order.
struct DataItems {
  std::vector<ssa::DataItem> items;
  // The byte offset just past the last item.
  u64 end = 0;
  // Receives each non-constant element, whose bytes stay zero in the items. If null, a non-constant element is
  // Unimplemented.
  std::vector<NonConstantElement> *non_constant = nullptr;
};

// Returns true if the error code reports a non-constant expression.
bool is_not_constant(ConstantErrorCode code) {
  return code == ConstantErrorCode::NotConstant || code == ConstantErrorCode::NotConstantInitializer;
}

// Appends zeros, merging them into a final run of zeros.
void append_zeros(DataItems &data, u64 count) {
  if (count == 0) return;
  else if (!data.items.empty() && std::holds_alternative<ssa::DataZeros>(data.items.back()))
    std::get<ssa::DataZeros>(data.items.back()).count += count;
  else data.items.push_back(ssa::DataZeros{count});
  data.end += count;
}

// Appends an item at a byte offset, zero-filling the gap before it. Callers must pass an offset no less than the end of
// the last item.
void place_item(DataItems &data, u64 offset, ssa::DataItem item, u64 size) {
  if (offset < data.end) throw std::logic_error("lower_data_definition: an initializer overlaps an earlier one");
  append_zeros(data, offset - data.end);
  data.items.push_back(std::move(item));
  data.end = offset + size;
}

// Returns the symbol of an address constant's base entity, or nullopt if the entity has none yet.
std::optional<bts::StringID> entity_symbol(ModuleState &state, EntityID entity) {
  const auto found = state.declarations.find(entity);
  if (found == state.declarations.end()) {
    const auto known = state.symbols.find(entity);
    if (known == state.symbols.end()) return std::nullopt;
    return known->second;
  }
  const Declaration &declaration = *found->second;
  if (const auto *function = std::get_if<const FunctionType *>(&declaration.type.type))
    return state.get_or_create_function_symbol(entity, declaration.name, **function);
  else return state.get_or_create_object_symbol(entity, declaration.name);
}

// Returns the value of a pointer or nullptr_t object, which is the address of the base's symbol plus the constant's
// offset, or the offset alone without a base. The base is an entity, a string literal or a compound literal. Returns
// nullopt if the expression is not constant.
std::expected<std::optional<ssa::DataValue>, Unimplemented> pointer_value(ModuleState &state,
                                                                          const Expression &expression,
                                                                          ssa::DataType type) {
  const auto address = evaluate_address_constant(expression, state.ctx.layout());
  if (!address && is_not_constant(address.error().code)) return std::nullopt;
  else if (!address) return std::unexpected(Unimplemented{address.error().site, "an initializer that is not constant"});
  const i64 offset = static_cast<i64>(address->offset);
  if (std::holds_alternative<std::monostate>(address->base)) return ssa::DataValue{type, {offset}};
  else if (const auto *entity = std::get_if<EntityID>(&address->base)) {
    const auto symbol = entity_symbol(state, *entity);
    if (!symbol) return std::unexpected(Unimplemented{expression.site, "the address of an undeclared entity"});
    return ssa::DataValue{type, {ssa::SymbolAddress{*symbol, offset}}};
  } else if (const auto *base = std::get_if<const Expression *>(&address->base)) {
    if (const auto *literal = std::get_if<StringLiteral>(&(*base)->node))
      return ssa::DataValue{type, {ssa::SymbolAddress{get_or_create_string_symbol(state, *literal), offset}}};
    const auto symbol = get_or_create_compound_literal_symbol(state, **base);
    if (!symbol) return std::unexpected(symbol.error());
    return ssa::DataValue{type, {ssa::SymbolAddress{*symbol, offset}}};
  } else return std::unexpected(Unimplemented{expression.site, "an address constant with an unknown base"});
}

// Returns the value of an integer object. Returns nullopt if the expression is not constant, and Unimplemented for a
// floating one.
std::expected<std::optional<ssa::DataValue>, Unimplemented> integer_data_value(const Expression &expression,
                                                                               ssa::DataType type) {
  const auto value = evaluate_arithmetic_constant(expression);
  if (!value && is_not_constant(value.error().code)) return std::nullopt;
  else if (!value) return std::unexpected(Unimplemented{value.error().site, "an initializer that is not constant"});
  const auto *integer = std::get_if<IntegerValue>(&*value);
  if (!integer) return std::unexpected(Unimplemented{expression.site, "a floating initializer"});
  const auto traits = integer_traits(integer->type);
  return ssa::DataValue{type, {traits && traits->is_signed ? as_signed(*integer) : static_cast<i64>(integer->bits)}};
}

// Returns the value of a scalar object. Returns nullopt if the expression is not constant, and Unimplemented if its
// width has no data type.
std::expected<std::optional<ssa::DataValue>, Unimplemented> scalar_value(ModuleState &state,
                                                                         const Expression &expression, TypeRef type,
                                                                         u64 size) {
  const ssa::DataType data_type{ssa::Encoding::Bits, static_cast<u8>(8 * size)};
  if (!ssa::is_valid(data_type))
    return std::unexpected(Unimplemented{expression.site, "an object of a size with no data type"});
  else if (is_pointer(type) || is_nullptr_t(type)) return pointer_value(state, expression, data_type);
  else return integer_data_value(expression, data_type);
}

// Returns the site of an initializer expression, or the fallback for a list.
SourceSite initializer_site(const Initializer &initializer, SourceSite fallback) {
  const auto *expression = std::get_if<Expression>(&initializer);
  return expression ? expression->site : fallback;
}

// Places the bytes of a string literal or #embed run at the offset, truncated to the capacity of the array.
void place_bytes(ModuleState &state, DataItems &data, u64 offset, std::string_view bytes, u64 capacity) {
  const std::string_view held = bytes.substr(0, std::min<u64>(bytes.size(), capacity));
  if (!held.empty()) place_item(data, offset, ssa::DataString{state.module.names.intern(held)}, held.size());
}

std::expected<void, Unimplemented> place_object(ModuleState &state, DataItems &data, u64 offset, QualifiedType type,
                                                const Initializer &initializer, SourceSite site);

// Places the elements of an array's initializer list. An #embed element covers one subscript per byte.
std::expected<void, Unimplemented> place_array(ModuleState &state, DataItems &data, u64 offset, const ArrayType &array,
                                               const InitializerList &list, SourceSite site) {
  const auto element_layout = object_layout(array.element.type, state.ctx.layout());
  if (!element_layout) return std::unexpected(Unimplemented{site, "an object with no size"});
  const u64 element_size = element_layout->size;
  for (const InitializerElement &element : list.elements) {
    const u64 element_offset = offset + element.index * element_size;
    const auto *expression = std::get_if<Expression>(&element.value);
    if (const auto *embed = expression ? std::get_if<EmbedExpression>(&expression->node) : nullptr) {
      if (element_size != 1) return std::unexpected(Unimplemented{expression->site, "an #embed run in a wide array"});
      place_bytes(state, data, element_offset, embed->bytes, embed->bytes.size());
    } else if (const auto placed = place_object(state, data, element_offset, array.element, element.value,
                                                initializer_site(element.value, site));
               !placed)
      return placed;
  }
  return {};
}

// Places the elements of a structure's or union's initializer list, each at its member's offset.
std::expected<void, Unimplemented> place_record(ModuleState &state, DataItems &data, u64 offset,
                                                const RecordType &record, const InitializerList &list,
                                                SourceSite site) {
  for (const InitializerElement &element : list.elements) {
    const Member &member = record.members()[element.index];
    const SourceSite element_site = initializer_site(element.value, site);
    if (member.width) return std::unexpected(Unimplemented{element_site, "a bit-field initializer"});
    else if (const auto placed = place_object(state, data, offset + member.offset, member.type, element.value,
                                              element_site);
             !placed)
      return placed;
  }
  return {};
}

// Places the initializer of the subobject at the offset. A subobject without an initializer stays zero (C23 6.7.10p20).
std::expected<void, Unimplemented> place_object(ModuleState &state, DataItems &data, u64 offset, QualifiedType type,
                                                const Initializer &initializer, SourceSite site) {
  const auto *list = std::get_if<InitializerList>(&initializer);
  const auto *expression = std::get_if<Expression>(&initializer);
  if (const auto *array = std::get_if<const ArrayType *>(&type.type)) {
    const auto *literal = expression ? std::get_if<StringLiteral>(&expression->node) : nullptr;
    if (list) return place_array(state, data, offset, **array, *list, site);
    else if (literal) {
      const auto layout = object_layout(type.type, state.ctx.layout());
      if (!layout) return std::unexpected(Unimplemented{site, "an object with no size"});
      place_bytes(state, data, offset, literal->bytes, layout->size);
      return {};
    } else return std::unexpected(Unimplemented{site, "an array initialized by an expression"});
  } else if (const auto *record = std::get_if<const RecordType *>(&type.type)) {
    if (list) return place_record(state, data, offset, **record, *list, site);
    else if (!data.non_constant) return std::unexpected(Unimplemented{site, "a record initialized by an expression"});
    else data.non_constant->push_back({offset, expression, type});
    return {};
  }
  // An empty list leaves a scalar zero (C23 6.7.10p11).
  else if (list) return {};
  const auto layout = object_layout(type.type, state.ctx.layout());
  if (!layout) return std::unexpected(Unimplemented{site, "an object with no size"});
  const auto value = scalar_value(state, *expression, type.type, layout->size);
  if (!value) return std::unexpected(value.error());
  else if (*value) place_item(data, offset, **value, layout->size);
  else if (!data.non_constant) return std::unexpected(Unimplemented{site, "an initializer that is not constant"});
  else if (!value_class_of(type.type, state.ctx.layout()))
    return std::unexpected(Unimplemented{site, "an initializer of a type with no value class"});
  else data.non_constant->push_back({offset, expression, type});
  return {};
}

// Appends the definition to the module. Throws std::logic_error if it fails verification, since lowering built a
// malformed definition.
void push_definition(ssa::Module &module, const ssa::DataDefinition &definition) {
  if (const auto errors = ssa::verify(definition, module); !errors.empty())
    throw std::logic_error("push_definition: " + ssa::to_string(errors.front().code, errors.front().argument));
  module.data.push_back(definition);
}

// The placed items of a data object.
struct DefinitionItems {
  std::span<ssa::DataItem> items;
  ObjectLayout layout;
};

// Places the initializer, if any, and zero-fills the rest of the object. Returns Unimplemented for an object with no
// size. Elements that are not constant go to the vector, if it is not null.
std::expected<DefinitionItems, Unimplemented> place_definition_items(ModuleState &state, QualifiedType type,
                                                                     const Initializer *initializer, SourceSite site,
                                                                     std::vector<NonConstantElement> *non_constant) {
  const auto layout = object_layout(type.type, state.ctx.layout());
  if (!layout) return std::unexpected(Unimplemented{site, "an object with no size"});
  DataItems data{.non_constant = non_constant};
  if (initializer) {
    if (const auto placed = place_object(state, data, 0, type, *initializer, site); !placed)
      return std::unexpected(placed.error());
  }
  append_zeros(data, layout->size - data.end);
  return DefinitionItems{state.module.arena.copy_array<ssa::DataItem>(data.items), *layout};
}

// Returns the stem followed by a period and the module index of the next data definition. The index makes each name
// unique, and no C identifier starts with a period.
bts::StringID anonymous_object_name(ssa::Module &module, std::string_view stem) {
  return module.names.intern(std::string(stem) + "." + std::to_string(module.data.size()));
}

ssa::StorageDuration data_duration(StorageDuration duration) {
  return duration == StorageDuration::Thread ? ssa::StorageDuration::Thread : ssa::StorageDuration::Static;
}

// Appends a definition of the declared object under the symbol and linkage. Returns Unimplemented for a construct not
// lowered yet.
std::expected<void, Unimplemented> define_object(ModuleState &state, const Declaration &declaration,
                                                 bts::StringID symbol, ssa::Linkage linkage) {
  const auto placed = place_definition_items(state, declaration.type,
                                             declaration.initializer ? &*declaration.initializer : nullptr,
                                             declaration.name_site, nullptr);
  if (!placed) return std::unexpected(placed.error());
  push_definition(state.module, {.name = symbol,
                                 .linkage = linkage,
                                 .duration = data_duration(declaration.duration),
                                 .constant = declaration.type.qualifiers.is_const,
                                 .alignment = std::max<u32>(placed->layout.align, declaration.alignment),
                                 .items = placed->items});
  return {};
}

} // namespace

bts::StringID get_or_create_string_symbol(ModuleState &module_state, const StringLiteral &literal) {
  ssa::Module &module = module_state.module;
  const auto unit_layout = object_layout(literal.unit, module_state.ctx.layout());
  if (!unit_layout) throw std::logic_error("get_or_create_string_symbol: the code unit has no layout");
  const u32 alignment = unit_layout->align;
  const bts::StringID bytes = module.names.intern(literal.bytes);
  const auto [entry, inserted] = module_state.string_symbols.try_emplace(std::pair{bytes, alignment});
  if (!inserted) return entry->second;
  // The new entry is already counted, so the first literal gets index 0.
  const std::size_t index = module_state.string_symbols.size() - 1;
  entry->second = module.names.intern(index == 0 ? ".str" : ".str." + std::to_string(index));
  const std::array items{ssa::DataItem{ssa::DataString{bytes}}};
  push_definition(module, {.name = entry->second,
                           .linkage = ssa::Linkage::Internal,
                           .constant = true,
                           .alignment = alignment,
                           .items = module.arena.copy_array<ssa::DataItem>(items)});
  return entry->second;
}

std::expected<InitializerImage, Unimplemented> create_initializer_image(ModuleState &module_state, QualifiedType type,
                                                                        const Initializer &initializer,
                                                                        SourceSite site) {
  InitializerImage image;
  const auto placed = place_definition_items(module_state, type, &initializer, site, &image.non_constant_elements);
  if (!placed) return std::unexpected(placed.error());
  ssa::Module &module = module_state.module;
  image.symbol = anonymous_object_name(module, ".const");
  push_definition(module, {.name = image.symbol,
                           .linkage = ssa::Linkage::Internal,
                           .constant = true,
                           .alignment = placed->layout.align,
                           .items = placed->items});
  return image;
}

std::expected<bts::StringID, Unimplemented> get_or_create_compound_literal_symbol(ModuleState &module_state,
                                                                                  const Expression &expression) {
  const auto &literal = std::get<CompoundLiteral>(expression.node);
  if (const auto found = module_state.symbols.find(literal.entity); found != module_state.symbols.end())
    return found->second;
  const auto placed =
      place_definition_items(module_state, expression.type, literal.initializer, expression.site, nullptr);
  if (!placed) return std::unexpected(placed.error());
  ssa::Module &module = module_state.module;
  const bts::StringID symbol = anonymous_object_name(module, ".compoundliteral");
  push_definition(module, {.name = symbol,
                           .linkage = ssa::Linkage::Internal,
                           .duration = data_duration(literal.duration),
                           .constant = expression.type.qualifiers.is_const,
                           .alignment = std::max<u32>(placed->layout.align, literal.alignment),
                           .items = placed->items});
  module_state.symbols.emplace(literal.entity, symbol);
  return symbol;
}

std::expected<void, Unimplemented> lower_data_definition(ModuleState &module_state, const Declaration &declaration) {
  const auto linkage = declaration.storage == StorageClass::Static ? ssa::Linkage::Internal : ssa::Linkage::External;
  return define_object(module_state, declaration,
                       module_state.get_or_create_object_symbol(declaration.entity, declaration.name), linkage);
}

std::expected<void, Unimplemented> lower_static_local(ModuleState &module_state, bts::StringID function,
                                                      const Declaration &declaration) {
  ssa::Module &module = module_state.module;
  const std::string base = std::string(module.names.text(function)) + "." +
                           std::string(module_state.ctx.idents().text(declaration.name));
  const bts::StringID symbol = unique_symbol(module, base, [&](bts::StringID name) {
    return std::ranges::any_of(module.data, [&](const ssa::DataDefinition &data) { return data.name == name; });
  });
  // Registers the symbol first, so the initializer can take the address of the object.
  module_state.symbols.emplace(declaration.entity, symbol);
  return define_object(module_state, declaration, symbol, ssa::Linkage::Internal);
}

} // namespace pepp::tc::c
