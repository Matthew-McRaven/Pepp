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

#include "core/langs/c/types/composite.hpp"
#include <array>
#include <catch/catch.hpp>
#include "core/langs/c/ast/expression.hpp"
#include "core/langs/c/context.hpp"
#include "core/langs/c/types/builtin.hpp"

TEST_CASE("C composite types merge compatible types and reject the rest",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:unit][arch:*]") {
  using namespace pepp::tc;
  using namespace pepp::tc::c;

  CompileContext ctx(rv32_data_layout());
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
  // The composite takes a constant size first, then a size expression, then '*' (C23 6.2.7p3).
  const Expression size{}, other_size{};
  const auto variable_length_array = [&](const Expression *expression) {
    return QualifiedType{*types.array_of({.element = int_type, .is_variable = true, .size_expression = expression}),
                         {}};
  };
  CHECK(variable_length_array(&size) != variable_length_array(&other_size));
  CHECK(composite(variable_length_array(&size), array_of(int_type, 3)) == array_of(int_type, 3));
  CHECK(composite(variable_length_array(&size), variable_length_array(&other_size)) == variable_length_array(&size));
  CHECK(composite(variable_length_array(nullptr), variable_length_array(&size)) == variable_length_array(&size));
  CHECK(composite(array_of(int_type, std::nullopt), variable_length_array(nullptr)) == variable_length_array(nullptr));
  const auto rows = pointer_to(array_of(int_type, 3));
  const auto open_rows = pointer_to(array_of(int_type, std::nullopt));
  CHECK(composite(function(int_type, {open_rows.type}), function(int_type, {rows.type})) ==
        function(int_type, {rows.type}));

  CHECK(composite(function(int_type, {int_type.type}), function(int_type, {int_type.type}, Prototype::Variadic)) ==
        std::nullopt);
  CHECK(composite(function(int_type, {int_type.type}), function(int_type, {})) == std::nullopt);
  CHECK(composite(function(int_type, {int_type.type}), function(float_type, {int_type.type})) == std::nullopt);

  // An empty identifier list agrees with a prototype only if it has no ellipsis and every parameter is compatible with
  // its promoted type.
  const auto unprototyped = function(int_type, {}, Prototype::None);
  CHECK(composite(unprototyped, function(int_type, {int_type.type})) == function(int_type, {int_type.type}));
  CHECK(composite(function(int_type, {rows.type}), unprototyped) == function(int_type, {rows.type}));
  CHECK(composite(unprototyped, function(int_type, {float_type.type})) == std::nullopt);
  CHECK(composite(unprototyped, function(int_type, {int_type.type}, Prototype::Variadic)) == std::nullopt);

  // An enumeration is compatible with its underlying type, here unsigned int, and their composite is the enumeration.
  const auto enumeration = [&] {
    auto *type = types.make_enum({}, nullptr);
    types.define_enum(*type, builtins.get(IntKind::UInt), std::array{Enumerator{{}, 1}});
    return QualifiedType{type, {}};
  };
  const QualifiedType color = enumeration(), shape = enumeration();
  const QualifiedType uint_type{builtins.get(IntKind::UInt), {}};
  CHECK(composite(color, uint_type) == color);
  CHECK(composite(uint_type, color) == color);
  CHECK(composite(color, int_type) == std::nullopt);
  CHECK(composite(color, shape) == std::nullopt);
  // The default argument promotions convert this enumeration to a compatible type, so a prototype with a parameter of
  // this type agrees with an empty identifier list.
  CHECK(composite(unprototyped, function(int_type, {color.type})) == function(int_type, {color.type}));
}

TEST_CASE("C record and enum compatibility follows the tag, the members and the standard",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:unit][arch:*]") {
  using namespace pepp::tc;
  using namespace pepp::tc::c;

  for (const auto standard : {LangStandard::C17, LangStandard::C23}) {
    CAPTURE(standard);
    CompileOptions options;
    options.std = standard;
    CompileContext ctx(rv32_data_layout(), options);
    auto &types = ctx.types();
    auto &builtins = ctx.builtin_types();
    const auto tag = ctx.idents().intern("T"), next = ctx.idents().intern("next");
    const auto value = ctx.idents().intern("value"), other = ctx.idents().intern("other");
    const TypeRef int_type = builtins.get(IntKind::Int), long_type = builtins.get(IntKind::Long);
    // Returns a complete record. The member `next` points back to it, and every other member has the number type.
    const auto record_of = [&](StructOrUnion kind, IdentID record_tag, TypeRef number,
                               std::initializer_list<IdentID> names) {
      auto *record = types.make_record(kind, record_tag);
      std::vector<Member> members;
      for (const auto name : names) {
        const TypeRef type = name == next ? TypeRef{types.pointer_to({record, {}})} : number;
        members.push_back({name, {type, {}}});
      }
      REQUIRE(types.complete_record(*record, members));
      return TypeRef{record};
    };
    const auto compatible = [&](TypeRef lhs, TypeRef rhs) { return are_compatible(lhs, rhs, types, builtins); };

    using enum StructOrUnion;
    const bool is_c23 = standard == LangStandard::C23;

    // Returns a new defined enumeration. Every call uses the tag T and the same enumerator.
    const auto enumeration = [&] {
      auto *type = types.make_enum(tag, nullptr);
      types.define_enum(*type, builtins.get(IntKind::UInt), std::array{Enumerator{value, 1}});
      return TypeRef{type};
    };
    CHECK(compatible(enumeration(), enumeration()) == is_c23);

    const auto list = record_of(Struct, tag, int_type, {next, value});
    CHECK(compatible(list, record_of(Struct, tag, int_type, {next, value})) == is_c23);
    CHECK_FALSE(compatible(list, record_of(Struct, tag, int_type, {next, other})));
    CHECK_FALSE(compatible(list, record_of(Struct, tag, long_type, {next, value})));
    CHECK_FALSE(compatible(list, record_of(Struct, tag, int_type, {value, next})));
    CHECK_FALSE(compatible(list, record_of(Struct, other, int_type, {next, value})));
    CHECK_FALSE(compatible(list, record_of(Union, tag, int_type, {next, value})));
    CHECK_FALSE(compatible(list, TypeRef{types.make_record(Struct, tag)}));
    CHECK_FALSE(compatible(record_of(Struct, {}, int_type, {value}), record_of(Struct, {}, int_type, {value})));
    // Returns a structure whose only member is an anonymous struct or union with one member of the given type.
    const auto with_anonymous = [&](StructOrUnion kind, TypeRef number) {
      return record_of(Struct, tag, record_of(kind, {}, number, {value}), {IdentID{}});
    };
    CHECK(compatible(with_anonymous(Struct, int_type), with_anonymous(Struct, int_type)) == is_c23);
    CHECK_FALSE(compatible(with_anonymous(Struct, int_type), with_anonymous(Struct, long_type)));
    CHECK_FALSE(compatible(with_anonymous(Struct, int_type), with_anonymous(Union, int_type)));
    const TypeRef inner = record_of(Struct, {}, int_type, {value});
    CHECK(compatible(record_of(Union, tag, inner, {next, IdentID{}}),
                     record_of(Union, tag, inner, {IdentID{}, next})) == is_c23);
    // Returns a complete structure or union with the given members.
    const auto record_with = [&](StructOrUnion kind, const std::vector<Member> &members) {
      auto *record = types.make_record(kind, tag);
      REQUIRE(types.complete_record(*record, members));
      return TypeRef{record};
    };
    const Member field{value, {int_type, {}}, 3}, wider{value, {int_type, {}}, 4}, unnamed{{}, {int_type, {}}, 3};
    CHECK(compatible(record_with(Struct, {field}), record_with(Struct, {field})) == is_c23);
    CHECK_FALSE(compatible(record_with(Struct, {field}), record_with(Struct, {wider})));
    CHECK(compatible(record_with(Struct, {unnamed}), record_with(Struct, {unnamed})) == is_c23);
    // Each unnamed bit-field in the left union needs its own corresponding member in the right one.
    CHECK_FALSE(compatible(record_with(Union, {unnamed, unnamed}),
                           record_with(Union, {unnamed, {next, {builtins.get(BuiltinKind::Char), {}}}})));
    // C23 matches union members by name, in any order.
    CHECK(compatible(record_of(Union, tag, int_type, {next, value}), record_of(Union, tag, int_type, {value, next})) ==
          is_c23);
  }
}

TEST_CASE("C record compatibility requires equal layouts under #pragma pack",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:unit][arch:*]") {
  using namespace pepp::tc;
  using namespace pepp::tc::c;

  CompileOptions options;
  options.std = LangStandard::C23;
  CompileContext ctx(rv32_data_layout(), options);
  auto &types = ctx.types();
  auto &builtins = ctx.builtin_types();
  const auto tag = ctx.idents().intern("T"), first = ctx.idents().intern("first"), last = ctx.idents().intern("last");
  const QualifiedType char_type{builtins.get(BuiltinKind::Char), {}}, int_type{builtins.get(IntKind::Int), {}};
  // Returns a complete structure with every member aligned to at most the cap, or uncapped for 0.
  const auto structure = [&](IdentID name, const std::vector<Member> &members, u8 cap) {
    auto *record = types.make_record(StructOrUnion::Struct, name);
    REQUIRE(types.complete_record(*record, members, cap));
    return QualifiedType{record, {}};
  };
  const auto compatible = [&](QualifiedType lhs, QualifiedType rhs) {
    return are_compatible(lhs, rhs, types, builtins);
  };

  const std::vector<Member> number{{first, char_type}, {last, int_type}};
  CHECK(compatible(structure(tag, number, 1), structure(tag, number, 1)));
  CHECK_FALSE(compatible(structure(tag, number, 0), structure(tag, number, 1)));
  // Both sizes are 12 and both alignments are 1, but packing moves the array from offset 8 to 5.
  const std::vector<Member> array{
      {first, char_type}, {{}, int_type, 30}, {last, {*types.array_of(char_type, 4), {}}}, {{}, int_type, 0}};
  CHECK_FALSE(compatible(structure(tag, array, 0), structure(tag, array, 1)));
  // Only the layout of the anonymous structure differs.
  const auto with_anonymous = [&](u8 cap) {
    const auto inner = structure({}, number, cap);
    return structure(tag, {{IdentID{}, inner}, {ctx.idents().intern("tail"), int_type}}, 0);
  };
  CHECK(compatible(with_anonymous(1), with_anonymous(1)));
  CHECK_FALSE(compatible(with_anonymous(0), with_anonymous(1)));
}
