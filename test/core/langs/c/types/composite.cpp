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

#include <catch/catch.hpp>
#include "core/langs/c/context.hpp"
#include "core/langs/c/types/builtin.hpp"
#include "core/langs/c/types/composite.hpp"

TEST_CASE("C composite types merge compatible types and reject the rest",
          "[scope:core][scope:core.langs][kind:unit][arch:*]") {
  using namespace pepp::tc::c;

  CompileContext ctx(rv32());
  auto &types = ctx.types();
  auto &builtins = ctx.builtin_types();
  const auto composite = [&](QualifiedType lhs, QualifiedType rhs) {
    return composite_type(lhs, rhs, types, builtins);
  };
  const auto pointer_to = [&](QualifiedType pointee) { return QualifiedType{types.pointer_to(pointee), {}}; };
  const auto array_of = [&](QualifiedType element, std::optional<u64> count) {
    return QualifiedType{*types.array_of(element, count), {}};
  };
  const auto function = [&](QualifiedType result, std::vector<TypeRef> parameters,
                            Prototype prototype = Prototype::Fixed) {
    return QualifiedType{*types.function_of(result, parameters, prototype), {}};
  };
  const QualifiedType int_type{builtins.get(IntKind::Int), {}};
  const QualifiedType float_type{builtins.get(BuiltinKind::Float), {}};

  CHECK(composite({builtins.get(BuiltinKind::Char), {}}, {builtins.get(IntKind::SChar), {}}) == std::nullopt);
  CHECK(composite(int_type, {int_type.type, {.is_const = true}}) == std::nullopt);
  const QualifiedType const_int{int_type.type, {.is_const = true}};
  CHECK(are_compatible(int_type, int_type, types, builtins));
  CHECK_FALSE(are_compatible(int_type, const_int, types, builtins));

  // Arrays take the known size, including under a pointer parameter of a function.
  CHECK(composite(array_of(int_type, std::nullopt), array_of(int_type, 3)) == array_of(int_type, 3));
  CHECK(composite(array_of(int_type, 2), array_of(int_type, 3)) == std::nullopt);
  const auto rows = pointer_to(array_of(int_type, 3));
  const auto open_rows = pointer_to(array_of(int_type, std::nullopt));
  CHECK(composite(function(int_type, {open_rows.type}), function(int_type, {rows.type})) ==
        function(int_type, {rows.type}));

  CHECK(composite(function(int_type, {int_type.type}), function(int_type, {int_type.type}, Prototype::Variadic)) ==
        std::nullopt);
  CHECK(composite(function(int_type, {int_type.type}), function(int_type, {})) == std::nullopt);
  CHECK(composite(function(int_type, {int_type.type}), function(float_type, {int_type.type})) == std::nullopt);

  // An empty identifier list agrees with a prototype only if it has no ellipsis and no parameter changed by the default
  // promotions.
  const auto unprototyped = function(int_type, {}, Prototype::None);
  CHECK(composite(unprototyped, function(int_type, {int_type.type})) == function(int_type, {int_type.type}));
  CHECK(composite(function(int_type, {rows.type}), unprototyped) == function(int_type, {rows.type}));
  CHECK(composite(unprototyped, function(int_type, {float_type.type})) == std::nullopt);
  CHECK(composite(unprototyped, function(int_type, {int_type.type}, Prototype::Variadic)) == std::nullopt);
}
