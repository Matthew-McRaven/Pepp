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

// Composes types with the interner, which owns the results.
class Composer {
public:
  Composer(TypeInfo &types, const BuiltinTypes &builtins) : _types(types), _builtins(builtins) {}

  // Types with different qualifiers are incompatible (C23 6.7.3p11).
  std::optional<QualifiedType> compose(QualifiedType lhs, QualifiedType rhs) {
    if (lhs.qualifiers != rhs.qualifiers) return std::nullopt;
    else if (const auto type = compose(lhs.type, rhs.type)) return QualifiedType{*type, lhs.qualifiers};
    else return std::nullopt;
  }

  // Returns the composite of two unqualified types, or nullopt if the types are incompatible.
  std::optional<TypeRef> compose(TypeRef lhs, TypeRef rhs) {
    if (lhs == rhs) return lhs;
    else if (lhs.index() != rhs.index()) return std::nullopt;
    else if (const auto *pointer = std::get_if<const PointerType *>(&lhs))
      return compose_pointer(**pointer, *std::get<const PointerType *>(rhs));
    else if (const auto *array = std::get_if<const ArrayType *>(&lhs))
      return compose_array(**array, *std::get<const ArrayType *>(rhs));
    else if (const auto *function = std::get_if<const FunctionType *>(&lhs))
      return compose_function(**function, *std::get<const FunctionType *>(rhs));
    else if (const auto *record = std::get_if<const RecordType *>(&lhs))
      return compose_record(**record, *std::get<const RecordType *>(rhs));
    else return std::nullopt;
  }

private:
  // Returns a pointer to the composite of the pointees.
  std::optional<TypeRef> compose_pointer(const PointerType &lhs, const PointerType &rhs) {
    if (const auto pointee = compose(lhs.pointee, rhs.pointee)) return TypeRef{_types.pointer_to(*pointee)};
    else return std::nullopt;
  }

  // If both arrays have a size, the sizes must be equal (C23 6.7.6.2p6). Otherwise the composite takes the size of
  // whichever has one (C23 6.2.7p3).
  std::optional<TypeRef> compose_array(const ArrayType &lhs, const ArrayType &rhs) {
    const auto element = compose(lhs.element, rhs.element);
    if (!element || (lhs.count && rhs.count && *lhs.count != *rhs.count)) return std::nullopt;
    else if (const auto array = _types.array_of(*element, lhs.count ? lhs.count : rhs.count)) return TypeRef{*array};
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
    if (_types.options().std < CStd::C23 || lhs.kind() != rhs.kind() || !lhs.tag() || lhs.tag() != rhs.tag() ||
        !lhs.is_complete() || !rhs.is_complete())
      return std::nullopt;
    // A member may point back to its record, so treat records already under comparison as compatible.
    const std::pair pair{&lhs, &rhs};
    if (std::ranges::find(_comparing, pair) != _comparing.end()) return TypeRef{&lhs};
    _comparing.push_back(pair);
    const bool corresponding = have_corresponding_members(lhs, rhs);
    _comparing.pop_back();
    if (corresponding) return TypeRef{&lhs};
    else return std::nullopt;
  }

  // Returns true if the members correspond one to one, with equal names and compatible types (C23 6.2.7p1). Structures
  // must also declare corresponding members in the same order.
  bool have_corresponding_members(const RecordType &lhs, const RecordType &rhs) {
    const auto correspond = [&](const Member &left, const Member &right) {
      return left.name == right.name && compose(left.type, right.type);
    };
    if (lhs.members().size() != rhs.members().size()) return false;
    else if (lhs.kind() == TagTypeKind::Struct) return std::ranges::equal(lhs.members(), rhs.members(), correspond);
    else
      return std::ranges::all_of(lhs.members(), [&](const Member &left) {
        const auto right = std::ranges::find(rhs.members(), left.name, &Member::name);
        return right != rhs.members().end() && correspond(left, *right);
      });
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
  // or a parameter changed by the default argument promotions.
  std::optional<std::vector<TypeRef>> adopt_prototype(const FunctionType &prototype) {
    const auto survives = [&](TypeRef type) { return default_argument_promotion(type, _builtins) == type; };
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

  TypeInfo &_types;
  const BuiltinTypes &_builtins;
  std::vector<std::pair<const RecordType *, const RecordType *>> _comparing;
};

} // namespace

std::optional<QualifiedType> composite_type(QualifiedType lhs, QualifiedType rhs, TypeInfo &types,
                                            const BuiltinTypes &builtins) {
  return Composer(types, builtins).compose(lhs, rhs);
}

bool are_compatible(TypeRef lhs, TypeRef rhs, TypeInfo &types, const BuiltinTypes &builtins) {
  return Composer(types, builtins).compose(lhs, rhs).has_value();
}

bool are_compatible(QualifiedType lhs, QualifiedType rhs, TypeInfo &types, const BuiltinTypes &builtins) {
  return composite_type(lhs, rhs, types, builtins).has_value();
}

} // namespace pepp::tc::c
