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
#pragma once

#include <cstddef>
#include <expected>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <variant>
#include "core/compile/target/data_layout.hpp"
#include "core/langs/c/entity_attribute.hpp"
#include "core/langs/c/options.hpp"
#include "core/langs/c/pp_ident.hpp"
#include "core/langs/c/source_site.hpp"

namespace pepp::bts {
class ObjectArena;
}

namespace pepp::tc::c {

struct ArrayType;
struct BitIntType;
struct BuiltinType;
enum class BuiltinKind : u8;
class EnumType;
struct FunctionType;
enum class LayoutError : u8;
struct Expression;
struct PointerType;
class RecordType;
struct TypedefType;

// An interned type. get_as() and the predicates look through typedef names and drop their qualifiers.
class TypeRef {
public:
  // Creates the absent type.
  TypeRef() noexcept = default;
  template <typename Type> TypeRef(const Type *type) noexcept : _type(type) {}

  // Unlike get_as(), passes the visitor a TypedefType for a typedef name.
  template <typename Visitor> decltype(auto) visit(Visitor &&visitor) const {
    return std::visit(std::forward<Visitor>(visitor), _type);
  }

  explicit operator bool() const noexcept { return address() != nullptr; }
  // Ignores typedef names at every level. Compare address() to tell them apart.
  bool operator==(const TypeRef &other) const noexcept { return canonical().address() == other.canonical().address(); }

  // Returns the type without typedef names at any level.
  TypeRef canonical() const noexcept;
  bool is_canonical() const noexcept { return address() == canonical().address(); }
  // Returns an address that distinguishes two typedef names for one type.
  const void *address() const noexcept {
    return visit([](const auto *type) -> const void * { return type; });
  }

private:
  template <typename Type> friend const Type *get_as(TypeRef type) noexcept;

  // Returns the type without its outermost typedef names or their qualifiers.
  TypeRef desugared() const noexcept;

  std::variant<const BuiltinType *, const BitIntType *, const PointerType *, const ArrayType *, const FunctionType *,
               const RecordType *, const EnumType *, const TypedefType *>
      _type;
};

// Returns the Type under any typedef names, or null. For TypedefType, returns the outermost typedef name.
template <typename Type> const Type *get_as(TypeRef type) noexcept {
  if constexpr (!std::is_same_v<Type, TypedefType>) type = type.desugared();
  const auto *alternative = std::get_if<const Type *>(&type._type);
  return alternative ? *alternative : nullptr;
}

// Like get_as(), but callers must know that the type is a Type.
template <typename Type> const Type &cast_as(TypeRef type) {
  if (const auto *result = get_as<Type>(type)) return *result;
  else throw std::logic_error("cast_as: the type is of another kind");
}

} // namespace pepp::tc::c

template <> struct std::hash<pepp::tc::c::TypeRef> {
  std::size_t operator()(const pepp::tc::c::TypeRef &type) const noexcept {
    return std::hash<const void *>{}(type.canonical().address());
  }
};

namespace pepp::tc::c {

struct TypeQualifiers {
  bool is_const = false;
  bool is_volatile = false;
  bool is_restrict = false;

  bool operator==(const TypeQualifiers &) const = default;

  // Returns true if every qualifier set in the argument is also set in this.
  bool includes(const TypeQualifiers &other) const noexcept {
    return (is_const || !other.is_const) && (is_volatile || !other.is_volatile) && (is_restrict || !other.is_restrict);
  }
};

// A predicate selecting qualifiers.
using QualifierTest = bool (*)(const TypeQualifiers &) noexcept;

// A type reference with every qualifier of its outermost level, which replace those of a typedef name. C23 does not
// specify where a name's qualifiers are kept, and keeping them in one place is simplest.
struct QualifiedType {
  TypeRef type;
  TypeQualifiers qualifiers;

  bool operator==(const QualifiedType &) const = default;
};

struct PointerType {
  QualifiedType pointee;
  PrimitiveSpec spec;
  // The pointer type without typedef names, or absent if the pointee has none.
  TypeRef canonical = {};
};

struct ArrayType {
  // The element carries the array's qualifiers (C23 6.2.5p31).
  QualifiedType element;
  // Unset for an unknown or variable size.
  std::optional<u64> count = std::nullopt;
  // An array of unknown size is not variable, so a variable size without an expression is '*' (C23 6.7.6.2p4).
  bool is_variable = false;
  // The size converted to size_t. Two expressions make two types. Owned by the long arena.
  const Expression *size_expression = nullptr;
  // The array type without typedef names, or absent if the element has none.
  TypeRef canonical = {};
};

// A function type's prototype form. None is () before C23.
enum class Prototype : u8 { None, Fixed, Variadic };

struct FunctionType {
  // Unqualified (C23 6.7.6.3p4).
  TypeRef result;
  // Parameter types after adjustment and without qualifiers, as compared by C23 6.7.6.3p14. The long arena owns the
  // array.
  std::span<const TypeRef> parameters;
  Prototype prototype;
  // The function type without typedef names, or absent if the result and parameters have none.
  TypeRef canonical = {};
};

// The keyword of a structure or union specifier (C23 6.7.2.1p1).
enum class StructOrUnion : u8 { Struct, Union };

// A member of a structure or union.
struct Member {
  // Falsey for an anonymous member and for an unnamed bit-field.
  IdentID name;
  QualifiedType type;
  // The width in bits of a bit-field, absent for any other member.
  std::optional<u16> width = std::nullopt;
  // The strictest alignment specified by the member's declaration, in bytes, or 0 (C23 6.7.5p7).
  u32 alignment = 0;
  // In bytes from the start of the record. For a bit-field, the last boundary of the member's alignment at or before
  // its first bit. TypeTable::complete_record sets it.
  u64 offset = 0;
  // The distance in bits from that byte to the bit-field's first bit, in allocation order. Under #pragma pack, the
  // bit-field can extend past the storage unit starting there. TypeTable::complete_record sets it.
  u16 bit_offset = 0;
  EntityAttribute deprecated = {};

  // Returns true for an anonymous structure or union. An unnamed bit-field has a width, so it is not anonymous.
  bool is_anonymous() const noexcept { return !name && !width; }
  // Returns true for an unnamed bit-field, which has a width and no name.
  bool is_unnamed_bit_field() const noexcept { return !name && width; }
};

// A structure or union type. Compare by address, since each new tag or untagged specifier creates a distinct type.
class RecordType {
public:
  RecordType(const RecordType &) = delete;
  RecordType &operator=(const RecordType &) = delete;

  StructOrUnion kind() const noexcept { return _kind; }
  // Falsey for an untagged record.
  IdentID tag() const noexcept { return _tag; }
  bool is_complete() const noexcept { return !_members.empty(); }
  std::span<const Member> members() const noexcept { return _members; }
  // Callers must check that the record is complete.
  ObjectLayout layout() const noexcept { return _object_layout; }

private:
  // TypeTable creates these.
  friend class TypeTable;

  RecordType(StructOrUnion kind, IdentID tag) noexcept : _kind(kind), _tag(tag) {}

  StructOrUnion _kind;
  IdentID _tag;
  // The long arena owns the array.
  std::span<const Member> _members;
  ObjectLayout _object_layout{};
};

struct Enumerator {
  IdentID name;
  // The value's bits in the underlying type. Bits above that type's width are zero.
  u64 value;
  bool operator==(const Enumerator &) const = default;
};

// An enumerated type. Compare by address, since each new tag or untagged specifier creates a distinct type.
class EnumType {
public:
  EnumType(const EnumType &) = delete;
  EnumType &operator=(const EnumType &) = delete;

  // Falsey for an untagged enumeration.
  IdentID tag() const noexcept { return _tag; }
  // Without a fixed underlying type, an enumeration is incomplete until the '}' closing its enumerator list (C23
  // 6.7.2.3p5, p6).
  bool is_complete() const noexcept { return _underlying_type != nullptr; }
  bool has_fixed_underlying_type() const noexcept { return _has_fixed_underlying_type; }
  // Null until the enumeration is complete.
  const BuiltinType *underlying_type() const noexcept { return _underlying_type; }
  // False until define_enum adds the enumerators. A fixed underlying type completes the enumeration before then.
  bool is_defined() const noexcept { return !_enumerators.empty(); }
  // Returns the enumerators in declaration order.
  std::span<const Enumerator> enumerators() const noexcept { return _enumerators; }

private:
  // TypeTable creates these.
  friend class TypeTable;

  EnumType(IdentID tag, const BuiltinType *fixed_underlying_type) noexcept
      : _tag(tag), _underlying_type(fixed_underlying_type),
        _has_fixed_underlying_type(fixed_underlying_type != nullptr) {}

  IdentID _tag;
  const BuiltinType *_underlying_type;
  bool _has_fixed_underlying_type;
  std::span<const Enumerator> _enumerators{};
};

// A type denoted by a typedef name (C23 6.7.8p3). Compare by address, since a name can denote different types in
// different scopes.
struct TypedefType {
  IdentID name;
  QualifiedType type;
  // Where the name was first declared.
  SourceSite site;
};

enum class TypeQualifierError : u8 { RestrictRequiresPointer, QualifiedFunction };
enum class ArrayTypeError : u8 { IncompleteElement, FunctionElement, FlexibleArrayMemberElement };
enum class FunctionTypeError : u8 { ArrayOrFunctionResult };

// Returns false for TypeRef{}, the absent type.
bool is_builtin(TypeRef type, BuiltinKind kind) noexcept;
bool is_void(TypeRef type) noexcept;
bool is_bool(TypeRef type) noexcept;
bool is_nullptr_t(TypeRef type) noexcept;
bool is_function(TypeRef type) noexcept;
bool is_pointer(TypeRef type) noexcept;
bool is_array(TypeRef type) noexcept;
bool is_incomplete_array(TypeRef type) noexcept;
// Returns true for an array of variable size, or with an element of such a type (C23 6.7.6.2p4).
bool is_variable_length_array(TypeRef type) noexcept;
// Returns true for a variable length array type or a type derived from one (C23 6.7.6p3). Skips parameter types.
bool is_variably_modified(TypeRef type) noexcept;
// Returns true for an array of size '*' or a type derived from one (C23 6.7.6.2p4). Skips parameter types.
bool has_unspecified_size(TypeRef type) noexcept;
bool is_record(TypeRef type) noexcept;
bool is_union(TypeRef type) noexcept;
// Returns true for a character type (C23 6.2.5p19): char, signed char or unsigned char.
bool is_character(TypeRef type) noexcept;
// Returns the innermost element type of an array, or a non-array type unchanged.
QualifiedType strip_array_types(QualifiedType type) noexcept;
// Returns true if the type, or the innermost element type of an array, is const or has a const member (C23 6.3.2.1p1).
bool has_const_element_or_member(QualifiedType type) noexcept;
// Returns true if the test accepts the qualifiers of the type, of its innermost array element, or of any member at any
// depth.
bool has_qualified_element_or_member(QualifiedType type, QualifierTest test) noexcept;
// Returns true for a structure ending in a flexible array member, and for a union containing such a structure,
// directly or through nested unions (C23 6.7.2.1p3).
bool has_flexible_array_member(TypeRef type) noexcept;
// Returns the direct member with the name, searching into anonymous members, or null if there is none.
const Member *find_member(const RecordType &record, IdentID name) noexcept;
// Returns the position of the member in the record's members().
u64 member_index(const RecordType &record, const Member &member) noexcept;
// Returns the index of the first initializable member at or after the given index, or none if there is none. An unnamed
// bit-field takes no initializer (C23 6.7.10p10).
std::optional<u64> next_initializable_member(std::span<const Member> members, u64 from) noexcept;
// Returns the index of the first subobject initialized by a list in an array, structure or union (C23 6.7.10p18). A
// complete record has a named member (C23 6.7.2.1p10), which takes an initializer, so the search always finds one.
u64 first_subobject(TypeRef object) noexcept;
// Returns the qualified type a pointer points to, or null for any other type.
const QualifiedType *pointee_of(TypeRef type) noexcept;
// Returns the function type pointed to by a pointer, or null for any other type.
const FunctionType *pointee_function_of(TypeRef type) noexcept;
// Returns true if the type is a pointer to void, qualified or not.
bool is_void_pointer(TypeRef type) noexcept;
// Returns true if the type is a pointer to an object type, which includes void (C23 6.2.5p23).
bool is_object_pointer(TypeRef type) noexcept;
// Returns true unless the type is void, a function, an array of unknown size, or an incomplete structure, union or
// enumeration.
bool is_complete_object(TypeRef type) noexcept;
// Returns true for void or a complete object type, as required of a called or defined function's result (C23
// 6.5.2.2p1, 6.9.1p3). An array passes, so function_of rejects an array result.
bool is_void_or_complete_object(TypeRef type) noexcept;

// Keeps only the qualifiers a typedef name lacks, after dropping each name with a qualifier that the type lacks.
QualifiedType with_local_qualifiers(QualifiedType type) noexcept;

// Returns the type name of C23 6.7.7 (e.g., "const char *", "int (*)[4]").
std::string to_string(const QualifiedType &type, const bts::HashedStringPool &idents);
// Returns the canonical type's name, or nullopt if to_string() already returns it.
std::optional<std::string> canonical_type_name(const QualifiedType &type, const bts::HashedStringPool &idents);
// Returns the quoted name with any other canonical name (e.g., "'u16' {aka 'unsigned short'}").
std::string quoted_type_name(const QualifiedType &type, const bts::HashedStringPool &idents);

// Returns the narrowest of int, long and long long wide enough for a range of values. If no value is negative, the type
// is unsigned (GCC's rule). The first width is in bits of the most negative value, sign bit included, or 0 if no value
// is negative. The second is in bits of the largest nonnegative value. Returns nullopt if no type is wide enough.
std::optional<IntKind> best_enum_type(u16 negative_bits, u16 positive_bits, const DataLayout &layout) noexcept;

class TypeTable {
public:
  // For maps keyed by types as written, where two typedef names for one type differ.
  struct AsWrittenHash {
    std::size_t operator()(const QualifiedType &type) const noexcept;
    std::size_t operator()(const ArrayType &array) const noexcept;
    std::size_t operator()(const FunctionType &function) const noexcept;
  };
  struct AsWrittenEqual {
    bool operator()(const QualifiedType &lhs, const QualifiedType &rhs) const noexcept;
    bool operator()(const ArrayType &lhs, const ArrayType &rhs) const noexcept;
    bool operator()(const FunctionType &lhs, const FunctionType &rhs) const noexcept;
  };

  TypeTable(const DataLayout &layout, const CompileOptions &options, bts::ObjectArena &arena);
  TypeTable(const TypeTable &) = delete;
  TypeTable &operator=(const TypeTable &) = delete;

  const CompileOptions &options() const noexcept { return _options; }
  // Intern a pointer to a type from this compilation. The descriptor lives until arena reset.
  const PointerType *pointer_to(QualifiedType pointee);
  // Intern an array type. Pass nullopt if its size is unknown. The descriptor lives until arena reset.
  std::expected<const ArrayType *, ArrayTypeError> array_of(QualifiedType element, std::optional<u64> count);
  // Intern the array type. Its size may be variable.
  std::expected<const ArrayType *, ArrayTypeError> array_of(const ArrayType &array);
  // Intern a function type, dropping the result's qualifiers. The descriptor lives until arena reset.
  std::expected<const FunctionType *, FunctionTypeError>
  function_of(QualifiedType result, std::span<const TypeRef> parameters, Prototype prototype);
  // Make an incomplete record, which lives until arena reset.
  RecordType *make_record(StructOrUnion kind, IdentID tag);
  // Lay out a copy of the members and complete the record. On a layout error, the record stays incomplete. Callers must
  // pass at least one member and an incomplete record. Callers must pass an array of unknown size only as the last
  // member of a structure (C23 6.7.2.1p3). A nonzero cap on field alignment lowers each member's alignment (see
  // record_layout).
  std::expected<void, LayoutError> complete_record(RecordType &record, std::span<const Member> members,
                                                   u8 maximum_field_alignment = 0);
  // Make an enumeration, which lives until arena reset. A null fixed underlying type leaves it incomplete.
  EnumType *make_enum(IdentID tag, const BuiltinType *fixed_underlying_type);
  // Returns how many struct, union and enum types were made. Compare two counts to detect a new one.
  std::size_t tag_type_count() const noexcept { return _tag_type_count; }
  // Complete and define the enumeration with an underlying type and a copy of the enumerators. For a fixed underlying
  // type, callers must pass that type. Callers must pass an undefined enumeration and at least one enumerator.
  void define_enum(EnumType &enumeration, const BuiltinType *underlying, std::span<const Enumerator> enumerators);
  // Returns a new typedef name, qualified like the type. The TypedefType lives until arena reset.
  QualifiedType make_typedef(IdentID name, QualifiedType type, SourceSite site);
  // Returns the type without typedef names at any level.
  static QualifiedType canonical_type(QualifiedType type) noexcept { return {type.type.canonical(), type.qualifiers}; }
  // Returns the pointer type that replaces an array or function type, or nullopt otherwise (C23 6.3.2.1p3, p4).
  std::optional<TypeRef> decayed_type(TypeRef type);
  // Returns the type with '*' in place of each variable size, as at function prototype scope (C23 6.7.6.2p5).
  TypeRef with_unspecified_sizes(TypeRef type);
  // Returns a parameter's adjusted type. A pointer replaces an array or function type (C23 6.7.6.3p6, p7).
  QualifiedType adjust_parameter(QualifiedType type);
  // For an array, qualify the element (C23 6.7.3p10) and drop any typedef name.
  std::expected<QualifiedType, TypeQualifierError> qualify(QualifiedType type, TypeQualifiers added);
  // Returns the type with its qualifiers removed. For an array, remove the element's qualifiers (C23 6.2.5p31).
  QualifiedType unqualified(QualifiedType type);

private:
  // Intern an array and its canonical form. Callers must pass a valid element.
  const ArrayType *intern_array(ArrayType array);

  // Owned by the compile context, which must outlive this TypeTable.
  const DataLayout &_layout;
  const CompileOptions &_options;
  bts::ObjectArena &_arena;
  std::unordered_map<QualifiedType, const PointerType *, AsWrittenHash, AsWrittenEqual> _pointers;
  std::unordered_map<ArrayType, const ArrayType *, AsWrittenHash, AsWrittenEqual> _arrays;
  std::unordered_map<FunctionType, const FunctionType *, AsWrittenHash, AsWrittenEqual> _functions;
  std::size_t _tag_type_count = 0;
};

} // namespace pepp::tc::c
