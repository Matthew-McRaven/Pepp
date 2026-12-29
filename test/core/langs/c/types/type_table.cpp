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
#include <catch/catch.hpp>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>
#include "core/langs/c/context.hpp"
#include "core/langs/c/types/builtin.hpp"

TEST_CASE("C pointer types retain qualifiers at each level",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:unit][arch:*]") {
  using namespace pepp::tc;
  using namespace pepp::tc::c;

  for (const auto &layout : {pep10_data_layout(), rv32_data_layout()}) {
    CAPTURE(layout.arch);
    CompileContext ctx(layout);
    const auto *int_type = ctx.builtin_types().get(IntKind::Int);
    auto &types = ctx.types();

    const auto const_int = types.qualify({int_type, {}}, {.is_const = true});
    REQUIRE(const_int);
    const auto *pointer_to_const = types.pointer_to(*const_int);
    const auto *pointer_to_int = types.pointer_to({int_type, {}});
    const auto const_pointer = types.qualify({pointer_to_int, {}}, {.is_const = true});
    REQUIRE(const_pointer);

    CHECK(pointer_to_const != pointer_to_int);
    CHECK(pointer_to_const->pointee == *const_int);
    CHECK_FALSE(pointer_to_int->pointee.qualifiers.is_const);
    CHECK(const_pointer->qualifiers.is_const);
    CHECK(const_pointer->type == TypeRef{pointer_to_int});
    CHECK(types.pointer_to(*const_int) == pointer_to_const);
    CHECK(pointer_to_const->spec ==
          (layout.arch == pepp::Architecture::PEP10 ? PrimitiveSpec{2, 2} : PrimitiveSpec{4, 4}));

    const auto restricted_pointer = types.qualify({pointer_to_int, {}}, {.is_volatile = true, .is_restrict = true});
    REQUIRE(restricted_pointer);
    CHECK(restricted_pointer->qualifiers.is_volatile);
    CHECK(restricted_pointer->qualifiers.is_restrict);
    CHECK(types.qualify({int_type, {}}, {.is_restrict = true}) ==
          std::unexpected(TypeQualifierError::RestrictRequiresPointer));

    // An array and its element are identically qualified (C23 6.2.5p31), so unqualified also strips the element.
    const auto int_array = QualifiedType{*types.array_of({int_type, {}}, 3), {}};
    const auto const_array = types.qualify(int_array, {.is_const = true});
    REQUIRE(const_array);
    CHECK(types.unqualified(*const_pointer) == QualifiedType{pointer_to_int, {}});
    CHECK(types.unqualified(*const_array) == int_array);
    const auto star_array = QualifiedType{*types.array_of({.element = {int_type, {}}, .is_variable = true}), {}};
    const auto const_star_array = types.qualify(star_array, {.is_const = true});
    REQUIRE(const_star_array);
    CHECK(has_unspecified_size(const_star_array->type));
    CHECK(types.unqualified(*const_star_array) == star_array);

    // Records are distinct by address. An incomplete record cannot be an array element.
    const auto *incomplete = types.make_record(StructOrUnion::Struct, {});
    CHECK(types.make_record(StructOrUnion::Struct, {}) != incomplete);
    CHECK(types.array_of({incomplete, {}}, 3) == std::unexpected(ArrayTypeError::IncompleteElement));

    // A const qualifier counts at any depth, through arrays and nested records.
    const auto record_of = [&](QualifiedType member_type) {
      auto *record = types.make_record(StructOrUnion::Struct, {});
      const Member members[]{{{}, member_type}};
      REQUIRE(types.complete_record(*record, members));
      return QualifiedType{record, {}};
    };
    const auto const_array_record = record_of(*const_array);
    CHECK(has_const_element_or_member(record_of(*const_int)));
    CHECK(has_const_element_or_member(const_array_record));
    CHECK(has_const_element_or_member(record_of({*types.array_of(const_array_record, 2), {}})));
    // A pointer to const is not itself const.
    CHECK_FALSE(has_const_element_or_member(record_of({pointer_to_const, {}})));
    CHECK_FALSE(has_const_element_or_member({const_int->type, {}}));

    const auto *outer_pointer = types.pointer_to(*const_pointer);
    CHECK(outer_pointer->pointee == *const_pointer);
    ctx.reset_short();
    CHECK(ctx.types().pointer_to(*const_pointer) == outer_pointer);

    ctx.reset();
    const auto *void_type = ctx.builtin_types().get(BuiltinKind::Void);
    const auto *pointer_to_void = ctx.types().pointer_to({void_type, {}});
    CHECK(ctx.types().qualify({pointer_to_void, {}}, {.is_restrict = true}));
    CHECK(pointer_to_void->spec == layout.ptr_t);
  }
}

TEST_CASE("C types print as type names", "[scope:core][scope:core.langs][scope:core.langs.c][kind:unit][arch:*]") {
  using namespace pepp::tc;
  using namespace pepp::tc::c;

  CompileContext ctx(pep10_data_layout());
  auto &types = ctx.types();
  const TypeQualifiers const_qualified{.is_const = true};
  const TypeRef int_type = ctx.builtin_types().get(IntKind::Int);
  const TypeRef char_type = ctx.builtin_types().get(BuiltinKind::Char);
  const TypeRef pointer_to_const_pointer = types.pointer_to({types.pointer_to({char_type, {}}), const_qualified});
  const auto pointer_to = [&](TypeRef pointee) { return TypeRef{types.pointer_to({pointee, {}})}; };
  const auto array_of = [&](QualifiedType element, std::optional<u64> count) {
    return TypeRef{*types.array_of(element, count)};
  };
  const auto function_of = [&](TypeRef result, std::vector<TypeRef> parameters, Prototype prototype) {
    return TypeRef{*types.function_of({result, {}}, parameters, prototype)};
  };

  const auto row = types.make_typedef(ctx.idents().intern("row"), {array_of({int_type, {}}, 4), {}}, {}).type;

  const std::pair<QualifiedType, std::string_view> cases[]{
      {{}, "<<NULL TYPE>>"},
      {{ctx.builtin_types().get(IntKind::ULLong), {.is_const = true, .is_volatile = true}},
       "const volatile unsigned long long"},
      {{ctx.builtin_types().get(BitIntType{12, true}), {}}, "unsigned _BitInt(12)"},
      {{types.make_record(StructOrUnion::Struct, ctx.idents().intern("S")), {}}, "struct S"},
      {{types.make_record(StructOrUnion::Union, {}), {.is_volatile = true}}, "volatile union (unnamed)"},
      {{types.make_enum(ctx.idents().intern("E"), nullptr), {}}, "enum E"},
      {{types.pointer_to({char_type, const_qualified}), {}}, "const char *"},
      {{pointer_to(char_type), {.is_const = true, .is_restrict = true}}, "char *const restrict"},
      {{pointer_to_const_pointer, {}}, "char *const *"},
      {{array_of({int_type, const_qualified}, 4), {}}, "const int[4]"},
      {{array_of({pointer_to(char_type), const_qualified}, std::nullopt), {}}, "char *const[]"},
      {{pointer_to(array_of({array_of({int_type, {}}, 4), {}}, 3)), {}}, "int (*)[3][4]"},
      {{pointer_to(row), {}}, "row *"},
      {{function_of(int_type, {}, Prototype::Fixed), {}}, "int (void)"},
      {{function_of(int_type, {}, Prototype::None), {}}, "int ()"},
      {{function_of(int_type, {}, Prototype::Variadic), {}}, "int (...)"},
      // An array of pointers to functions returning a pointer to a function.
      {{array_of({pointer_to(function_of(pointer_to(function_of(char_type, {int_type}, Prototype::Fixed)),
                                         {pointer_to(int_type), int_type}, Prototype::Variadic)),
                  {}},
                 2),
        {}},
       "char (*(*[2])(int *, int, ...))(int)"},
  };
  for (const auto &[type, expected] : cases) CHECK(to_string(type, ctx.idents()) == expected);

  // Two types that differ only in typedef names are equal, but intern apart.
  const TypeRef pointer_to_array = pointer_to(array_of({int_type, {}}, 4));
  CHECK(pointer_to(row) == pointer_to_array);
  CHECK(pointer_to(row).address() != pointer_to_array.address());
}
