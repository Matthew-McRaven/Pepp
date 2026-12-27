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
#include "core/langs/c/types/type_info.hpp"

TEST_CASE("C pointer types retain qualifiers at each level", "[scope:core][scope:core.langs][kind:unit][arch:*]") {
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
