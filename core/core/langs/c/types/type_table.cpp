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

#include "core/langs/c/types/type_table.hpp"
#include <algorithm>
#include <array>
#include <fmt/format.h>
#include <fmt/ranges.h>
#include <functional>
#include <new>
#include <ranges>
#include <stdexcept>
#include <type_traits>
#include <vector>
#include "core/ds/alloc/object_arena.hpp"
#include "core/langs/c/types/builtin.hpp"
#include "core/langs/c/types/layout.hpp"
#include "core/macros.hpp"

namespace pepp::tc::c {

namespace {

// Intern a descriptor under a key, copying it into the arena on first use. Returns the interned copy.
template <typename Map, typename T>
const T *intern(Map &table, const typename Map::key_type &key, const T &value, bts::ObjectArena &arena) {
  if (const auto entry = table.find(key); entry != table.end()) return entry->second;
  const auto *descriptor = arena.make<T>(value);
  return table.emplace(key, descriptor).first->second;
}

std::string_view specifiers_of(BuiltinKind kind) noexcept {
  switch (kind) {
  case BuiltinKind::SChar: return "signed char";
  case BuiltinKind::UChar: return "unsigned char";
  case BuiltinKind::Short: return "short";
  case BuiltinKind::UShort: return "unsigned short";
  case BuiltinKind::Int: return "int";
  case BuiltinKind::UInt: return "unsigned int";
  case BuiltinKind::Long: return "long";
  case BuiltinKind::ULong: return "unsigned long";
  case BuiltinKind::LLong: return "long long";
  case BuiltinKind::ULLong: return "unsigned long long";
  case BuiltinKind::Void: return "void";
  // Every standard since C99 has this keyword.
  case BuiltinKind::Bool: return "_Bool";
  case BuiltinKind::Char: return "char";
  case BuiltinKind::Float: return "float";
  case BuiltinKind::Double: return "double";
  case BuiltinKind::LongDouble: return "long double";
  case BuiltinKind::NullPtr: return "nullptr_t";
  }
  PEPP_UNREACHABLE();
}

// Returns the type specifiers of a type that is not derived, or a marker for an absent type.
std::string specifiers_of(TypeRef type, const bts::HashedStringPool &idents) {
  const auto tagged = [&](std::string_view keyword, IdentID tag) {
    return fmt::format("{} {}", keyword, tag ? idents.text(tag) : "(unnamed)");
  };
  if (type == TypeRef{}) return "<<NULL TYPE>>";
  else if (const auto *name = get_as<TypedefType>(type)) return std::string{idents.text(name->name)};
  else if (const auto *bit_int = get_as<BitIntType>(type))
    return fmt::format("{}_BitInt({})", bit_int->is_unsigned ? "unsigned " : "", bit_int->width);
  else if (const auto *record = get_as<RecordType>(type))
    return tagged(is_union(type) ? "union" : "struct", record->tag());
  else if (const auto *enumeration = get_as<EnumType>(type)) return tagged("enum", enumeration->tag());
  else return std::string{specifiers_of(cast_as<BuiltinType>(type).kind)};
}

// Returns the qualifiers, each followed by a space.
std::string qualifiers_text(const TypeQualifiers &qualifiers) {
  return fmt::format("{}{}{}", qualifiers.is_const ? "const " : "", qualifiers.is_volatile ? "volatile " : "",
                     qualifiers.is_restrict ? "restrict " : "");
}

// Returns the types between the parentheses of a function declarator.
std::string parameters_text(const FunctionType &function, const bts::HashedStringPool &idents) {
  if (function.prototype == Prototype::Fixed && function.parameters.empty()) return "void";
  const auto text = [&](TypeRef parameter) { return to_string({parameter, {}}, idents); };
  auto parameters = fmt::format("{}", fmt::join(function.parameters | std::views::transform(text), ", "));
  if (function.prototype == Prototype::Variadic) parameters += parameters.empty() ? "..." : ", ...";
  return parameters;
}

// Returns true if a space must separate the abstract declarator from a preceding keyword or tag.
bool needs_space(std::string_view declarator) { return !declarator.empty() && !declarator.starts_with('['); }

// Returns the type name (C23 6.7.7) that puts qualifiers and specifiers before an abstract declarator.
std::string specified_type_name(const QualifiedType &type, std::string_view declarator,
                                const bts::HashedStringPool &idents) {
  return fmt::format("{}{}{}{}", qualifiers_text(type.qualifiers), specifiers_of(type.type, idents),
                     needs_space(declarator) ? " " : "", declarator);
}

// Returns the type name (C23 6.7.7) formed by adding the derivations and specifiers of a type to an abstract
// declarator.
std::string derived_type_name(const QualifiedType &qualified, std::string_view declarator,
                              const bts::HashedStringPool &idents) {
  const auto type = with_local_qualifiers(qualified);
  if (get_as<TypedefType>(type.type)) return specified_type_name(type, declarator, idents);
  else if (const auto *pointee = pointee_of(type.type)) {
    std::string pointer = "*" + qualifiers_text(type.qualifiers);
    if (pointer.ends_with(' ') && !needs_space(declarator)) pointer.pop_back();
    pointer += declarator;
    // A '[' or '(' binds tighter than a '*'.
    if (!get_as<TypedefType>(pointee->type) && (is_array(pointee->type) || is_function(pointee->type)))
      pointer = fmt::format("({})", pointer);
    return derived_type_name(*pointee, pointer, idents);
  } else if (const auto *array = get_as<ArrayType>(type.type)) {
    const auto count = array->count ? std::to_string(*array->count) : array->is_variable ? "*" : "";
    return derived_type_name(array->element, fmt::format("{}[{}]", declarator, count), idents);
  } else if (const auto *function = get_as<FunctionType>(type.type)) {
    const auto parameters = parameters_text(*function, idents);
    return derived_type_name({function->result, {}}, fmt::format("{}({})", declarator, parameters), idents);
  } else return specified_type_name(type, declarator, idents);
}

// Returns true if the type, or a type it derives from, is an array passing the test. Skips parameter types.
bool has_array_derivation(TypeRef type, bool (*test)(const ArrayType &)) noexcept {
  if (const auto *pointee = pointee_of(type)) return has_array_derivation(pointee->type, test);
  else if (const auto *array = get_as<ArrayType>(type))
    return test(*array) || has_array_derivation(array->element.type, test);
  else if (const auto *function = get_as<FunctionType>(type)) return has_array_derivation(function->result, test);
  else return false;
}

} // namespace

std::optional<std::string> canonical_type_name(const QualifiedType &type, const bts::HashedStringPool &idents) {
  // Compare names, since to_string() drops some typedef names (e.g., an unqualified type under a const name).
  auto name = to_string(TypeTable::canonical_type(type), idents);
  if (name == to_string(type, idents)) return std::nullopt;
  else return name;
}

std::string quoted_type_name(const QualifiedType &type, const bts::HashedStringPool &idents) {
  const auto canonical = canonical_type_name(type, idents);
  return fmt::format("'{}'{}", to_string(type, idents), canonical ? fmt::format(" {{aka '{}'}}", *canonical) : "");
}

std::string to_string(const QualifiedType &type, const bts::HashedStringPool &idents) {
  return derived_type_name(type, "", idents);
}

std::optional<IntKind> best_enum_type(u16 negative_bits, u16 positive_bits, const DataLayout &layout) noexcept {
  constexpr std::array signed_kinds{IntKind::Int, IntKind::Long, IntKind::LLong};
  constexpr std::array unsigned_kinds{IntKind::UInt, IntKind::ULong, IntKind::ULLong};
  const bool is_signed = negative_bits > 0;
  // A signed type spends one bit on the sign of a positive value.
  const unsigned width = is_signed ? std::max<unsigned>(negative_bits, positive_bits + 1u) : positive_bits;
  const auto &kinds = is_signed ? signed_kinds : unsigned_kinds;
  const auto is_wide_enough = [&](IntKind kind) { return width <= layout.int_spec(kind).size * 8u; };
  const auto kind = std::ranges::find_if(kinds, is_wide_enough);
  // No integer type represents every value (C23 6.7.2.2p4).
  if (kind == kinds.end()) return std::nullopt;
  else return *kind;
}

TypeRef TypeRef::desugared() const noexcept {
  TypeRef type = *this;
  while (const auto *name = get_as<TypedefType>(type)) type = name->type.type;
  return type;
}

TypeRef TypeRef::canonical() const noexcept {
  const TypeRef type = desugared();
  TypeRef canonical;
  if (const auto *pointer = get_as<PointerType>(type)) canonical = pointer->canonical;
  else if (const auto *array = get_as<ArrayType>(type)) canonical = array->canonical;
  else if (const auto *function = get_as<FunctionType>(type)) canonical = function->canonical;
  return canonical ? canonical : type;
}

bool is_function(TypeRef type) noexcept { return get_as<FunctionType>(type) != nullptr; }

bool is_pointer(TypeRef type) noexcept { return get_as<PointerType>(type) != nullptr; }

bool is_array(TypeRef type) noexcept { return get_as<ArrayType>(type) != nullptr; }

bool is_incomplete_array(TypeRef type) noexcept { return is_array(type) && !is_complete_object(type); }

bool is_variable_length_array(TypeRef type) noexcept {
  const auto *array = get_as<ArrayType>(type);
  return array && (array->is_variable || is_variable_length_array(array->element.type));
}

bool is_variably_modified(TypeRef type) noexcept {
  return has_array_derivation(type, [](const ArrayType &array) { return array.is_variable; });
}

bool has_unspecified_size(TypeRef type) noexcept {
  return has_array_derivation(type, [](const ArrayType &array) { return array.is_variable && !array.size_expression; });
}

bool is_record(TypeRef type) noexcept { return get_as<RecordType>(type) != nullptr; }

bool is_union(TypeRef type) noexcept {
  const auto *record = get_as<RecordType>(type);
  return record && record->kind() == StructOrUnion::Union;
}

bool is_character(TypeRef type) noexcept {
  return is_builtin(type, BuiltinKind::Char) || is_builtin(type, BuiltinKind::SChar) ||
         is_builtin(type, BuiltinKind::UChar);
}

namespace {

bool has_qualified_member(TypeRef type, QualifierTest test) noexcept {
  const auto *record = get_as<RecordType>(type);
  if (!record) return false;
  else
    return std::ranges::any_of(
        record->members(), [test](const Member &member) { return has_qualified_element_or_member(member.type, test); });
}

bool is_const_qualified(const TypeQualifiers &qualifiers) noexcept { return qualifiers.is_const; }

} // namespace

QualifiedType strip_array_types(QualifiedType type) noexcept {
  while (const auto *array = get_as<ArrayType>(type.type)) type = array->element;
  return type;
}

bool has_const_element_or_member(QualifiedType type) noexcept {
  return has_qualified_element_or_member(type, is_const_qualified);
}

bool has_qualified_element_or_member(QualifiedType type, QualifierTest test) noexcept {
  // An array's qualifiers are on its element (C23 6.2.5p31).
  const auto element = strip_array_types(type);
  return test(element.qualifiers) || has_qualified_member(element.type, test);
}

bool has_flexible_array_member(TypeRef type) noexcept {
  const auto *record = get_as<RecordType>(type);
  if (!record || !record->is_complete()) return false;
  else if (record->kind() == StructOrUnion::Struct) return is_incomplete_array(record->members().back().type.type);
  else
    return std::ranges::any_of(record->members(),
                               [](const Member &member) { return has_flexible_array_member(member.type.type); });
}

const Member *find_member(const RecordType &record, IdentID name) noexcept {
  for (const Member &member : record.members())
    if (member.name == name || (member.is_anonymous() && find_member(cast_as<RecordType>(member.type.type), name)))
      return &member;
  return nullptr;
}

u64 member_index(const RecordType &record, const Member &member) noexcept { return &member - record.members().data(); }

u64 first_subobject(TypeRef object) noexcept {
  if (const auto *record = get_as<RecordType>(object)) return *next_initializable_member(record->members(), 0);
  else return 0;
}

std::optional<u64> next_initializable_member(std::span<const Member> members, u64 from) noexcept {
  const auto rest = members.subspan(from);
  const auto at = std::ranges::find_if(rest, [](const Member &member) { return !member.is_unnamed_bit_field(); });
  return at == rest.end() ? std::nullopt : std::optional<u64>{from + (at - rest.begin())};
}

const QualifiedType *pointee_of(TypeRef type) noexcept {
  const auto *pointer = get_as<PointerType>(type);
  return pointer ? &pointer->pointee : nullptr;
}

const FunctionType *pointee_function_of(TypeRef type) noexcept {
  const auto *pointee = pointee_of(type);
  return pointee ? get_as<FunctionType>(pointee->type) : nullptr;
}

bool is_void_pointer(TypeRef type) noexcept {
  const auto *pointee = pointee_of(type);
  return pointee && is_void(pointee->type);
}

bool is_object_pointer(TypeRef type) noexcept {
  const auto *pointee = pointee_of(type);
  return pointee && !is_function(pointee->type);
}

bool is_builtin(TypeRef type, BuiltinKind kind) noexcept {
  const auto *builtin = get_as<BuiltinType>(type);
  return builtin && builtin->kind == kind;
}

bool is_bool(TypeRef type) noexcept {
  // An enumeration converts like its underlying type (C23 6.7.2.2p15).
  const auto *enumeration = get_as<EnumType>(type);
  if (enumeration && enumeration->is_complete()) return enumeration->underlying_type()->kind == BuiltinKind::Bool;
  else return is_builtin(type, BuiltinKind::Bool);
}

bool is_nullptr_t(TypeRef type) noexcept { return is_builtin(type, BuiltinKind::NullPtr); }

bool is_void(TypeRef type) noexcept { return is_builtin(type, BuiltinKind::Void); }

bool is_complete_object(TypeRef type) noexcept {
  if (const auto *array = get_as<ArrayType>(type)) return array->count || array->is_variable;
  else if (const auto *record = get_as<RecordType>(type)) return record->is_complete();
  else if (const auto *enumeration = get_as<EnumType>(type)) return enumeration->is_complete();
  else return !is_void(type) && !is_function(type);
}

bool is_void_or_complete_object(TypeRef type) noexcept { return is_void(type) || is_complete_object(type); }

TypeTable::TypeTable(const DataLayout &layout, const CompileOptions &options, bts::ObjectArena &arena)
    : _layout(layout), _options(options), _arena(arena) {}

QualifiedType with_local_qualifiers(QualifiedType type) noexcept {
  while (const auto *name = get_as<TypedefType>(type.type)) {
    const auto [is_const, is_volatile, is_restrict] = name->type.qualifiers;
    auto &qualifiers = type.qualifiers;
    if (qualifiers.includes(name->type.qualifiers))
      return {type.type,
              {qualifiers.is_const && !is_const, qualifiers.is_volatile && !is_volatile,
               qualifiers.is_restrict && !is_restrict}};
    type.type = name->type.type;
  }
  return type;
}

std::size_t TypeTable::AsWrittenHash::operator()(const QualifiedType &type) const noexcept {
  const auto [is_const, is_volatile, is_restrict] = type.qualifiers;
  const auto qualifier_bits = static_cast<std::size_t>(is_const) | (static_cast<std::size_t>(is_volatile) << 1) |
                              (static_cast<std::size_t>(is_restrict) << 2);
  return std::hash<const void *>{}(type.type.address()) ^ qualifier_bits;
}

std::size_t TypeTable::AsWrittenHash::operator()(const ArrayType &array) const noexcept {
  const auto size_hash =
      std::hash<const Expression *>{}(array.size_expression) ^ static_cast<std::size_t>(array.is_variable);
  return operator()(array.element) ^ (std::hash<std::optional<u64>>{}(array.count) << 3) ^ (size_hash << 5);
}

std::size_t TypeTable::AsWrittenHash::operator()(const FunctionType &function) const noexcept {
  const std::hash<const void *> hash_address;
  auto hash = hash_address(function.result.address()) ^ static_cast<std::size_t>(function.prototype);
  for (const auto &parameter : function.parameters) hash = hash * 31 + hash_address(parameter.address());
  return hash;
}

bool TypeTable::AsWrittenEqual::operator()(const QualifiedType &lhs, const QualifiedType &rhs) const noexcept {
  return lhs.type.address() == rhs.type.address() && lhs.qualifiers == rhs.qualifiers;
}

bool TypeTable::AsWrittenEqual::operator()(const ArrayType &lhs, const ArrayType &rhs) const noexcept {
  return operator()(lhs.element, rhs.element) && lhs.count == rhs.count && lhs.is_variable == rhs.is_variable &&
         lhs.size_expression == rhs.size_expression;
}

bool TypeTable::AsWrittenEqual::operator()(const FunctionType &lhs, const FunctionType &rhs) const noexcept {
  return lhs.result.address() == rhs.result.address() && lhs.prototype == rhs.prototype &&
         std::ranges::equal(lhs.parameters, rhs.parameters, {}, &TypeRef::address, &TypeRef::address);
}

const PointerType *TypeTable::pointer_to(QualifiedType pointee) {
  if (const auto entry = _pointers.find(pointee); entry != _pointers.end()) return entry->second;
  PointerType pointer{pointee, _layout.ptr_t};
  if (!pointee.type.is_canonical()) pointer.canonical = pointer_to({pointee.type.canonical(), pointee.qualifiers});
  return intern(_pointers, pointee, pointer, _arena);
}

const ArrayType *TypeTable::intern_array(ArrayType array) {
  if (const auto entry = _arrays.find(array); entry != _arrays.end()) return entry->second;
  array.canonical = {};
  if (!array.element.type.is_canonical()) {
    ArrayType canonical = array;
    canonical.element.type = array.element.type.canonical();
    array.canonical = intern_array(canonical);
  }
  return intern(_arrays, array, array, _arena);
}

std::expected<const ArrayType *, ArrayTypeError> TypeTable::array_of(QualifiedType element, std::optional<u64> count) {
  return array_of(ArrayType{element, count});
}

std::expected<const ArrayType *, ArrayTypeError> TypeTable::array_of(const ArrayType &array) {
  const TypeRef element = array.element.type;
  if (is_function(element)) return std::unexpected(ArrayTypeError::FunctionElement);
  else if (!is_complete_object(element)) return std::unexpected(ArrayTypeError::IncompleteElement);
  // An array element may not have a flexible array member (C23 6.7.2.1p3).
  else if (has_flexible_array_member(element)) return std::unexpected(ArrayTypeError::FlexibleArrayMemberElement);
  else return intern_array(array);
}

std::expected<const FunctionType *, FunctionTypeError>
TypeTable::function_of(QualifiedType result, std::span<const TypeRef> parameters, Prototype prototype) {
  if (is_array(result.type) || is_function(result.type))
    return std::unexpected(FunctionTypeError::ArrayOrFunctionResult);
  const FunctionType key{result.type, parameters, prototype};
  if (const auto entry = _functions.find(key); entry != _functions.end()) return entry->second;
  // Copy the parameters, since the caller's span may expire before arena reset.
  FunctionType function{result.type, _arena.copy_array(parameters), prototype};
  if (!result.type.is_canonical() || !std::ranges::all_of(parameters, &TypeRef::is_canonical)) {
    std::vector<TypeRef> canonical_parameters;
    for (const TypeRef parameter : parameters) canonical_parameters.push_back(parameter.canonical());
    // The result passed the check above despite its typedef names, so the call succeeds.
    function.canonical = *function_of({result.type.canonical(), {}}, canonical_parameters, prototype);
  }
  return intern(_functions, function, function, _arena);
}

RecordType *TypeTable::make_record(StructOrUnion kind, IdentID tag) {
  static_assert(std::is_trivially_destructible_v<RecordType>, "only ObjectArena::make registers a destructor");
  ++_tag_type_count;
  return ::new (_arena.allocate(sizeof(RecordType), alignof(RecordType))) RecordType(kind, tag);
}

std::expected<void, LayoutError> TypeTable::complete_record(RecordType &record, std::span<const Member> members,
                                                            u8 maximum_field_alignment) {
  if (record.is_complete()) throw std::logic_error("complete_record: the record is already complete");
  else if (members.empty()) throw std::logic_error("complete_record: the member list is empty");
  // Only the last member of a structure may be a flexible array member (C23 6.7.2.1p3).
  else if (const auto leading = record.kind() == StructOrUnion::Struct ? members.first(members.size() - 1) : members;
           std::ranges::any_of(leading, [](const Member &member) { return is_incomplete_array(member.type.type); }))
    throw std::logic_error("complete_record: an array of unknown size is not the last member of a structure");
  const auto owned_members = _arena.copy_array(members);
  const auto computed = record_layout(record._kind, owned_members, _layout, maximum_field_alignment);
  if (!computed) return std::unexpected(computed.error());
  record._members = owned_members;
  record._object_layout = *computed;
  return {};
}

EnumType *TypeTable::make_enum(IdentID tag, const BuiltinType *fixed_underlying_type) {
  static_assert(std::is_trivially_destructible_v<EnumType>, "only ObjectArena::make registers a destructor");
  ++_tag_type_count;
  return ::new (_arena.allocate(sizeof(EnumType), alignof(EnumType))) EnumType(tag, fixed_underlying_type);
}

void TypeTable::define_enum(EnumType &enumeration, const BuiltinType *underlying,
                            std::span<const Enumerator> enumerators) {
  if (enumeration.is_defined()) throw std::logic_error("define_enum: the enumeration is already defined");
  else if (enumeration.has_fixed_underlying_type() && underlying != enumeration._underlying_type)
    throw std::logic_error("define_enum: the enumeration fixes a different underlying type");
  enumeration._underlying_type = underlying;
  enumeration._enumerators = _arena.copy_array(enumerators);
}

QualifiedType TypeTable::make_typedef(IdentID name, QualifiedType type, SourceSite site) {
  return {_arena.make<TypedefType>(name, type, site), type.qualifiers};
}

std::optional<TypeRef> TypeTable::decayed_type(TypeRef type) {
  if (const auto *array = get_as<ArrayType>(type)) return TypeRef{pointer_to(array->element)};
  else if (const auto *function = get_as<FunctionType>(type)) return TypeRef{pointer_to({function, {}})};
  else return std::nullopt;
}

TypeRef TypeTable::with_unspecified_sizes(TypeRef type) {
  if (!is_variably_modified(type)) return type;
  else if (const auto *pointee = pointee_of(type))
    return pointer_to({with_unspecified_sizes(pointee->type), pointee->qualifiers});
  else if (const auto *function = get_as<FunctionType>(type))
    return *function_of({with_unspecified_sizes(function->result), {}}, function->parameters, function->prototype);
  ArrayType array = cast_as<ArrayType>(type);
  array.element.type = with_unspecified_sizes(array.element.type);
  array.size_expression = nullptr;
  return *array_of(array);
}

QualifiedType TypeTable::adjust_parameter(QualifiedType type) {
  // Keep the typedef name of a function type, as GCC and Clang do in debugging information.
  if (is_function(type.type)) return {pointer_to(type), {}};
  else if (const auto pointer = decayed_type(type.type)) return {*pointer, {}};
  else return type;
}

std::expected<QualifiedType, TypeQualifierError> TypeTable::qualify(QualifiedType type, TypeQualifiers added) {
  const auto [is_const, is_volatile, is_restrict] = type.qualifiers;
  const TypeQualifiers qualifiers{is_const || added.is_const, is_volatile || added.is_volatile,
                                  is_restrict || added.is_restrict};
  if (added == TypeQualifiers{}) return type;
  // C23 does not specify how a type is shown to the user. Drop a qualified array's typedef name, the simplest choice,
  // since only the element then holds qualifiers.
  else if (const auto *array = get_as<ArrayType>(type.type)) {
    const auto element = qualify(array->element, qualifiers);
    if (!element) return element;
    ArrayType qualified_array = *array;
    qualified_array.element = *element;
    return QualifiedType{intern_array(qualified_array), {}};
  }
  // Qualifying a function type is undefined behavior (C23 6.7.3p10).
  else if (is_function(type.type) && qualifiers != TypeQualifiers{})
    return std::unexpected(TypeQualifierError::QualifiedFunction);
  // C23 6.7.3p2 allows restrict on pointers to object types and arrays of such pointers.
  else if (qualifiers.is_restrict && !is_object_pointer(type.type))
    return std::unexpected(TypeQualifierError::RestrictRequiresPointer);
  else return QualifiedType{type.type, qualifiers};
}

QualifiedType TypeTable::unqualified(QualifiedType type) {
  const auto *array = get_as<ArrayType>(type.type);
  if (!array) return {type.type, {}};
  ArrayType stripped = *array;
  stripped.element = unqualified(array->element);
  // Keep the typedef name if the element has no qualifiers.
  if (stripped.element == array->element) return type;
  else return {intern_array(stripped), {}};
}

} // namespace pepp::tc::c
