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

#include "core/langs/c/debug_info/types.hpp"
#include <algorithm>
#include <array>
#include <string>
#include <utility>
#include "core/langs/c/types/builtin.hpp"
#include "core/langs/c/types/layout.hpp"
#include "core/math/bitmanip/mask.hpp"

namespace pepp::tc::c {

using bts::DebugInfoTreeID;
using enum bts::Tags;
using enum bts::AttributeNames;
using enum bts::AttributeForms;

namespace {

struct Qualifier {
  bool TypeQualifiers::*flag;
  bts::Tags tag;
};
// Listed from the outermost modifier. DWARF 5 Figure 5.1 shows restrict outside const.
constexpr std::array qualifiers{
    Qualifier{&TypeQualifiers::is_restrict, DW_TAG_restrict_type},
    Qualifier{&TypeQualifiers::is_const, DW_TAG_const_type},
    Qualifier{&TypeQualifiers::is_volatile, DW_TAG_volatile_type},
};

// Returns the encoding of an arithmetic type (DWARF 5 Table 5.1).
bts::BaseTypeEncodings encoding_of(const BuiltinType &type) {
  using enum bts::BaseTypeEncodings;
  switch (type.rank) {
  case StandardIntRank::None: return DW_ATE_float;
  case StandardIntRank::Bool: return DW_ATE_boolean;
  case StandardIntRank::Char: return type.is_signed_integer ? DW_ATE_signed_char : DW_ATE_unsigned_char;
  default: return type.is_signed_integer ? DW_ATE_signed : DW_ATE_unsigned;
  }
}

void append_encoding(bts::DebugInfoTree &tree, DebugInfoTreeID entry, bts::BaseTypeEncodings encoding) {
  tree.append_attribute(entry, DW_AT_encoding, DW_FORM_data1, u64{std::to_underlying(encoding)});
}

// Returns the element's array type, or null. A typedef name ends the dimensions, since it has its own type entry.
const ArrayType *inner_dimension(const ArrayType &array) {
  const TypeRef element = array.element.type;
  return get_as<TypedefType>(element) ? nullptr : get_as<ArrayType>(element);
}

} // namespace

DebugInfoTreeID TypeEntries::get_or_create_type(const QualifiedType &type) {
  return get_or_create_local_type(with_local_qualifiers(type));
}

DebugInfoTreeID TypeEntries::get_or_create_local_type(const QualifiedType &type) {
  if (const auto found = _entries.find(type); found != _entries.end()) return found->second;
  else if (type.qualifiers != TypeQualifiers{}) return create_qualified_type(type);
  else return type.type.visit([&](const auto *unqualified) { return create_type(unqualified); });
}

void TypeEntries::append_type(DebugInfoTreeID entry, const QualifiedType &type) {
  if (const auto id = get_or_create_type(type)) _tree.append_attribute(entry, DW_AT_type, DW_FORM_ref4, id);
}

DebugInfoTreeID TypeEntries::create_entry(const QualifiedType &type, bts::Tags tag) {
  const auto ret = _tree.append_child(_tree.root(), tag);
  _entries.emplace(type, ret);
  return ret;
}

void TypeEntries::append_name(DebugInfoTreeID entry, IdentID name) {
  if (name) _tree.append_attribute(entry, DW_AT_name, DW_FORM_string, std::string{_ctx.idents().text(name)});
}

// DWARF 5 2.14.
void TypeEntries::append_coordinates(DebugInfoTreeID entry, SourceSite site) {
  const auto &sources = _ctx.locations();
  const auto [file, line] = sources.presumed_location(sources.expansion_location(site));
  if (!file || line == 0) return;
  _tree.append_attribute(entry, DW_AT_decl_file, DW_FORM_udata, bts::SourceFile{file.value});
  _tree.append_attribute(entry, DW_AT_decl_line, DW_FORM_udata, u64{line});
}

// DWARF 5 3.3.1 and 3.3.2 for a subprogram, 5.10 for a function type.
void TypeEntries::append_function_type(DebugInfoTreeID entry, const FunctionType &type) {
  if (type.prototype != Prototype::None) _tree.append_flag(entry, DW_AT_prototyped);
  append_type(entry, {type.result, {}});
}

// DWARF 5 5.3.
DebugInfoTreeID TypeEntries::create_qualified_type(const QualifiedType &type) {
  const auto outermost =
      std::ranges::find_if(qualifiers, [&](const Qualifier &it) { return type.qualifiers.*it.flag; });
  const auto ret = create_entry(type, outermost->tag);
  auto modified = type;
  modified.qualifiers.*outermost->flag = false;
  if (const auto id = get_or_create_local_type(modified)) _tree.append_attribute(ret, DW_AT_type, DW_FORM_ref4, id);
  return ret;
}

DebugInfoTreeID TypeEntries::create_type(const BuiltinType *type) {
  if (type->kind == BuiltinKind::Void) return {};
  // DWARF 5 5.2.
  const bool is_unspecified = type->kind == BuiltinKind::NullPtr;
  const auto ret = create_entry({type, {}}, is_unspecified ? DW_TAG_unspecified_type : DW_TAG_base_type);
  _tree.append_attribute(ret, DW_AT_name, DW_FORM_string, to_string({type, {}}, _ctx.idents()));
  if (is_unspecified) return ret;
  append_encoding(_tree, ret, encoding_of(*type));
  _tree.append_attribute(ret, DW_AT_byte_size, DW_FORM_udata, u64{type->spec.size});
  return ret;
}

DebugInfoTreeID TypeEntries::create_type(const BitIntType *type) {
  using enum bts::BaseTypeEncodings;
  const auto ret = create_entry({type, {}}, DW_TAG_base_type);
  _tree.append_attribute(ret, DW_AT_name, DW_FORM_string, to_string({type, {}}, _ctx.idents()));
  append_encoding(_tree, ret, type->is_unsigned ? DW_ATE_unsigned : DW_ATE_signed);
  const u64 size = object_layout(type, _ctx.layout())->size;
  _tree.append_attribute(ret, DW_AT_byte_size, DW_FORM_udata, size);
  // DWARF 5 5.1 allows DW_AT_bit_size for a value narrower than its DW_AT_byte_size.
  if (type->width != 8 * size) _tree.append_attribute(ret, DW_AT_bit_size, DW_FORM_udata, u64{type->width});
  return ret;
}

// DWARF 5 5.3.
DebugInfoTreeID TypeEntries::create_type(const PointerType *type) {
  const auto ret = create_entry({type, {}}, DW_TAG_pointer_type);
  append_type(ret, type->pointee);
  return ret;
}

DebugInfoTreeID TypeEntries::create_type(const ArrayType *type) {
  const auto ret = create_entry({type, {}}, DW_TAG_array_type);
  const auto *innermost = type;
  while (const auto *inner = inner_dimension(*innermost)) innermost = inner;
  append_type(ret, innermost->element);
  // One array entry takes a subrange per dimension, leftmost first (DWARF 5 5.5).
  for (const auto *array = type; array; array = inner_dimension(*array)) {
    const auto dimension = _tree.append_child(ret, DW_TAG_subrange_type);
    append_type(dimension, {_ctx.builtin_types().size_type(), {}});
    // Omit the count of an array of unknown or variable size, as DWARF 5 5.13 allows.
    if (array->count) _tree.append_attribute(dimension, DW_AT_count, DW_FORM_udata, *array->count);
  }
  return ret;
}

// DWARF 5 5.10.
DebugInfoTreeID TypeEntries::create_type(const FunctionType *type) {
  const auto ret = create_entry({type, {}}, DW_TAG_subroutine_type);
  append_function_type(ret, *type);
  for (const auto &parameter : type->parameters)
    append_type(_tree.append_child(ret, DW_TAG_formal_parameter), {parameter, {}});
  if (type->prototype != Prototype::Fixed) _tree.append_child(ret, DW_TAG_unspecified_parameters);
  return ret;
}

// DWARF 5 5.7.1.
DebugInfoTreeID TypeEntries::create_type(const RecordType *type) {
  const auto ret = create_entry({type, {}}, is_union(type) ? DW_TAG_union_type : DW_TAG_structure_type);
  append_name(ret, type->tag());
  if (!type->is_complete()) {
    _tree.append_flag(ret, DW_AT_declaration);
    return ret;
  }
  _tree.append_attribute(ret, DW_AT_byte_size, DW_FORM_udata, type->layout().size);
  for (const auto &member : type->members())
    if (!member.is_unnamed_bit_field()) append_member(ret, member);
  return ret;
}

// DWARF 5 5.7.6.
void TypeEntries::append_member(DebugInfoTreeID record, const Member &member) {
  const auto entry = _tree.append_child(record, DW_TAG_member);
  append_name(entry, member.name);
  append_type(entry, member.type_as_written);
  if (!member.width) {
    _tree.append_attribute(entry, DW_AT_data_member_location, DW_FORM_udata, member.offset);
    return;
  }
  _tree.append_attribute(entry, DW_AT_bit_size, DW_FORM_udata, u64{*member.width});
  _tree.append_attribute(entry, DW_AT_data_bit_offset, DW_FORM_udata, data_bit_offset(member));
}

// DWARF 5 5.9.
DebugInfoTreeID TypeEntries::create_type(const EnumType *type) {
  const auto ret = create_entry({type, {}}, DW_TAG_enumeration_type);
  append_name(ret, type->tag());
  if (!type->is_defined()) _tree.append_flag(ret, DW_AT_declaration);
  const auto *underlying = type->underlying_type();
  if (!underlying) return ret;
  append_type(ret, {underlying, {}});
  _tree.append_attribute(ret, DW_AT_byte_size, DW_FORM_udata, u64{underlying->spec.size});
  for (const auto &enumerator : type->enumerators()) {
    const auto entry = _tree.append_child(ret, DW_TAG_enumerator);
    append_name(entry, enumerator.name);
    if (underlying->is_signed_integer)
      _tree.append_attribute(entry, DW_AT_const_value, DW_FORM_sdata,
                             bits::sign_extend(enumerator.value, underlying->spec.size));
    else _tree.append_attribute(entry, DW_AT_const_value, DW_FORM_udata, enumerator.value);
  }
  return ret;
}

// DWARF 5 5.4.
DebugInfoTreeID TypeEntries::create_type(const TypedefType *type) {
  const auto ret = create_entry({type, {}}, DW_TAG_typedef);
  append_name(ret, type->name);
  append_coordinates(ret, type->site);
  append_type(ret, type->type);
  return ret;
}

} // namespace pepp::tc::c
