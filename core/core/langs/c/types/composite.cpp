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

#include <algorithm>
#include <utility>
#include <vector>
#include "core/langs/c/types/arithmetic.hpp"
#include "core/langs/c/types/builtin.hpp"
#include "core/langs/c/types/composite.hpp"

namespace pepp::tc::c {

namespace {

// Returns the array giving its size to the composite type (C23 6.2.7p3).
const ArrayType &composite_size_array(const ArrayType &lhs, const ArrayType &rhs) {
  if (lhs.count || rhs.count) return lhs.count ? lhs : rhs;
  else if (lhs.size_expression || rhs.size_expression) return lhs.size_expression ? lhs : rhs;
  else return lhs.is_variable ? lhs : rhs;
}

// Builds composite types in the TypeTable, which owns them.
class Composer {
public:
  Composer(TypeTable &types, const BuiltinTypes &builtins) : _types(types), _builtins(builtins) {}

  // Types with different qualifiers are incompatible (C23 6.7.3p11).
  std::optional<QualifiedType> compose(QualifiedType lhs, QualifiedType rhs) {
    if (lhs.qualifiers != rhs.qualifiers) return std::nullopt;
    else if (const auto type = compose(lhs.type, rhs.type)) return QualifiedType{*type, lhs.qualifiers};
    else return std::nullopt;
  }

  // Returns the composite of two unqualified types, or nullopt if the types are incompatible.
  std::optional<TypeRef> compose(TypeRef lhs, TypeRef rhs) {
    const auto has_underlying_type = [](TypeRef enumerated, TypeRef underlying) {
      const auto *enumeration = get_as<EnumType>(enumerated);
      return enumeration && underlying == TypeRef{enumeration->underlying_type()};
    };
    // Keep the left type's typedef names. C23 leaves the choice open, and this one is simplest.
    if (lhs == rhs) return lhs;
    // An enumeration is compatible with its underlying type (C23 6.7.2.2p2, p15). As in GCC, the composite type is the
    // enumeration.
    else if (has_underlying_type(lhs, rhs)) return lhs;
    else if (has_underlying_type(rhs, lhs)) return rhs;
    else if (const auto *left = get_as<PointerType>(lhs), *right = get_as<PointerType>(rhs); left && right)
      return compose_pointer(*left, *right);
    else if (const auto *left = get_as<ArrayType>(lhs), *right = get_as<ArrayType>(rhs); left && right)
      return compose_array(*left, *right);
    else if (const auto *left = get_as<FunctionType>(lhs), *right = get_as<FunctionType>(rhs); left && right)
      return compose_function(*left, *right);
    else if (const auto *left = get_as<RecordType>(lhs), *right = get_as<RecordType>(rhs); left && right)
      return compose_record(*left, *right);
    else if (const auto *left = get_as<EnumType>(lhs), *right = get_as<EnumType>(rhs); left && right)
      return compose_enumeration(*left, *right);
    else return std::nullopt;
  }

private:
  // Returns a pointer to the composite of the pointees.
  std::optional<TypeRef> compose_pointer(const PointerType &lhs, const PointerType &rhs) {
    if (const auto pointee = compose(lhs.pointee, rhs.pointee)) return TypeRef{_types.pointer_to(*pointee)};
    else return std::nullopt;
  }

  // Two constant sizes must be equal (C23 6.7.6.2p6).
  std::optional<TypeRef> compose_array(const ArrayType &lhs, const ArrayType &rhs) {
    const auto element = compose(lhs.element, rhs.element);
    if (!element || (lhs.count && rhs.count && *lhs.count != *rhs.count)) return std::nullopt;
    ArrayType composite = composite_size_array(lhs, rhs);
    composite.element = *element;
    if (const auto array = _types.array_of(composite)) return TypeRef{*array};
    else return std::nullopt;
  }

  // Returns a function of the composite result and parameters. Prototype wins over an empty identifier list.
  std::optional<TypeRef> compose_function(const FunctionType &lhs, const FunctionType &rhs) {
    const auto result = compose(QualifiedType{lhs.result, {}}, QualifiedType{rhs.result, {}});
    const auto parameters = compose_parameters(lhs, rhs);
    const auto prototype = lhs.prototype == Prototype::None ? rhs.prototype : lhs.prototype;
    if (!result || !parameters) return std::nullopt;
    else if (const auto function = _types.function_of(*result, *parameters, prototype)) return TypeRef{*function};
    else return std::nullopt;
  }

  // Returns the first record if the second is compatible with it. C23 6.2.7p3 merges only array and function types, so
  // either record serves as the composite.
  std::optional<TypeRef> compose_record(const RecordType &lhs, const RecordType &rhs) {
    // Within one translation unit, C17 makes a record compatible only with itself (C17 6.2.7p1, as GCC applies it with
    // -std=c17). C23 also allows two complete structures, or two complete unions, with one tag and corresponding
    // members (C23 6.2.7p1).
    if (_types.options().std < LangStandard::C23 || lhs.kind() != rhs.kind() || !lhs.tag() || lhs.tag() != rhs.tag() ||
        !lhs.is_complete() || !rhs.is_complete() || !have_equal_layouts(lhs, rhs))
      return std::nullopt;
    // A member may point back to its record, so treat records already under comparison as compatible.
    const std::pair pair{&lhs, &rhs};
    if (std::ranges::find(_comparing, pair) != _comparing.end()) return TypeRef{&lhs};
    _comparing.push_back(pair);
    const auto compatible = [&](QualifiedType left, QualifiedType right) { return compose(left, right).has_value(); };
    const bool corresponding = have_corresponding_members(lhs.kind(), lhs.members(), rhs.members(), compatible);
    _comparing.pop_back();
    if (corresponding) return TypeRef{&lhs};
    else return std::nullopt;
  }

  // Returns the first enumeration if the second is compatible with it.
  std::optional<TypeRef> compose_enumeration(const EnumType &lhs, const EnumType &rhs) {
    // Within one translation unit, C17 makes an enumeration compatible only with itself (C17 6.2.7p1). C23 also allows
    // defined enumerations with one tag. Their enumerators may match in any order, since C23 6.2.7p1 orders only
    // structure members. Both must have one underlying type, and both or neither a fixed one.
    if (_types.options().std < LangStandard::C23 || !lhs.tag() || lhs.tag() != rhs.tag() || !lhs.is_defined() ||
        lhs.has_fixed_underlying_type() != rhs.has_fixed_underlying_type() ||
        lhs.underlying_type() != rhs.underlying_type() ||
        !std::ranges::is_permutation(lhs.enumerators(), rhs.enumerators()))
      return std::nullopt;
    else return TypeRef{&lhs};
  }

  // Returns the composite of the parameter lists, or nullopt if they disagree in length, ellipsis or a parameter type
  // (C23 6.7.6.3p14).
  std::optional<std::vector<TypeRef>> compose_parameters(const FunctionType &lhs, const FunctionType &rhs) {
    if (lhs.prototype == Prototype::None) return adopt_prototype(rhs);
    else if (rhs.prototype == Prototype::None) return adopt_prototype(lhs);
    else if (lhs.prototype != rhs.prototype || lhs.parameters.size() != rhs.parameters.size()) return std::nullopt;
    else return compose_lists(lhs.parameters, rhs.parameters);
  }

  // Returns the parameters of a prototype that agrees with an empty identifier list, or nullopt if it has an ellipsis
  // or a parameter incompatible with its promoted type.
  std::optional<std::vector<TypeRef>> adopt_prototype(const FunctionType &prototype) {
    // An enumeration with the rank of int or higher promotes to its underlying type, a different but compatible type.
    const auto survives = [&](TypeRef type) {
      return compose(default_argument_promotion(type, _builtins), type).has_value();
    };
    if (prototype.prototype == Prototype::Variadic || !std::ranges::all_of(prototype.parameters, survives))
      return std::nullopt;
    else return std::vector<TypeRef>(prototype.parameters.begin(), prototype.parameters.end());
  }

  // Both lists must have the same length.
  std::optional<std::vector<TypeRef>> compose_lists(std::span<const TypeRef> lhs, std::span<const TypeRef> rhs) {
    std::vector<TypeRef> parameters;
    for (std::size_t index = 0; index < lhs.size(); ++index) {
      if (const auto parameter = compose(lhs[index], rhs[index])) parameters.push_back(*parameter);
      else return std::nullopt;
    }
    return parameters;
  }

  TypeTable &_types;
  const BuiltinTypes &_builtins;
  std::vector<std::pair<const RecordType *, const RecordType *>> _comparing;
};

} // namespace

std::optional<QualifiedType> composite_type(QualifiedType lhs, QualifiedType rhs, TypeTable &types,
                                            const BuiltinTypes &builtins) {
  return Composer(types, builtins).compose(lhs, rhs);
}

bool have_equal_layouts(const RecordType &lhs, const RecordType &rhs) noexcept {
  return lhs.layout() == rhs.layout() &&
         std::ranges::equal(lhs.members(), rhs.members(), {}, &Member::offset, &Member::offset);
}

bool are_compatible(TypeRef lhs, TypeRef rhs, TypeTable &types, const BuiltinTypes &builtins) {
  return Composer(types, builtins).compose(lhs, rhs).has_value();
}

bool are_compatible(QualifiedType lhs, QualifiedType rhs, TypeTable &types, const BuiltinTypes &builtins) {
  return composite_type(lhs, rhs, types, builtins).has_value();
}

} // namespace pepp::tc::c
