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
#include "core/langs/c/types/layout.hpp"
#include <algorithm>
#include <array>
#include <catch/catch.hpp>
#include <vector>
#include "core/langs/c/context.hpp"
#include "core/langs/c/types/builtin.hpp"
#include "core/math/bitmanip/log2.hpp"
#include "core/math/bitmanip/mask.hpp"

TEST_CASE("C object layout derives size and alignment from the target",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:unit][arch:*]") {
  using namespace pepp::tc;
  using namespace pepp::tc::c;

  for (const auto &layout : {pep10_data_layout(), rv32_data_layout()}) {
    CAPTURE(layout.arch);
    CompileContext ctx(layout);
    auto &types = ctx.types();
    auto &builtins = ctx.builtin_types();
    const auto layout_of = [&](TypeRef type) { return object_layout(type, layout); };
    const auto array_of = [&](QualifiedType element, std::optional<u64> count) {
      return TypeRef{*types.array_of(element, count)};
    };
    const QualifiedType int_type{builtins.get(IntKind::Int), {}};
    const QualifiedType long_type{builtins.get(IntKind::Long), {}};
    const bool is_pep10 = layout.arch == pepp::Architecture::PEP10;

    CHECK(layout_of(int_type.type) == ObjectLayout{layout.int_t.size, layout.int_t.align});
    CHECK(layout_of(types.pointer_to(int_type)) == ObjectLayout{layout.ptr_t.size, layout.ptr_t.align});
    CHECK(layout_of(array_of(int_type, 3)) == ObjectLayout{3u * layout.int_t.size, layout.int_t.align});
    CHECK(layout_of(array_of({array_of(long_type, 2), {}}, 3)) ==
          ObjectLayout{6u * layout.long_t.size, layout.long_t.align});

    // A bit-precise integer has a power-of-two size, and is aligned no more strictly than long long.
    CHECK(layout_of(builtins.get(BitIntType{3, false})) == ObjectLayout{1, 1});
    CHECK(layout_of(builtins.get(BitIntType{24, true})) == ObjectLayout{4, std::min<u8>(4, layout.llong_t.align)});
    CHECK(layout_of(builtins.get(BitIntType{33, false})) == ObjectLayout{8, layout.llong_t.align});

    // An enumeration takes the layout of its underlying type. That type is the first of int, long and long long wide
    // enough for every value, unsigned if none is negative.
    const u16 int_bits = static_cast<u16>(layout.int_t.size * 8), wider = static_cast<u16>(int_bits + 1);
    const struct {
      u16 negative_bits, positive_bits;
      IntKind kind;
    } enumerations[]{{0, 1, IntKind::UInt},
                     {1, 1, IntKind::Int},
                     {0, wider, is_pep10 ? IntKind::ULong : IntKind::ULLong},
                     {1, int_bits, is_pep10 ? IntKind::Long : IntKind::LLong}};
    for (const auto &[negative_bits, positive_bits, kind] : enumerations) {
      auto *enumeration = types.make_enum({}, nullptr);
      CHECK(layout_of(enumeration) == std::unexpected(LayoutError::Unsized));
      const auto *underlying = builtins.get(*best_enum_type(negative_bits, positive_bits, layout));
      types.define_enum(*enumeration, underlying, std::array{Enumerator{{}, 0}});
      CHECK(enumeration->underlying_type() == builtins.get(kind));
      CHECK(layout_of(enumeration) == layout_of(builtins.get(kind)));
    }
    // No integer type holds both a negative value and 64 positive bits.
    CHECK_FALSE(best_enum_type(1, 64, layout));
    CHECK(layout_of(types.make_enum({}, builtins.get(IntKind::Long))) ==
          ObjectLayout{layout.long_t.size, layout.long_t.align});

    CHECK(layout_of(builtins.get(BuiltinKind::Void)) == std::unexpected(LayoutError::Unsized));
    CHECK(layout_of(array_of(int_type, std::nullopt)) == std::unexpected(LayoutError::Unsized));
    const TypeRef star_array = *types.array_of({.element = int_type, .is_variable = true});
    CHECK(layout_of(array_of({star_array, {}}, 2)) == std::unexpected(LayoutError::VariableSize));
    CHECK(type_alignment(star_array, layout) == layout.int_t.align);
    CHECK(layout_of(*types.function_of(int_type, {}, Prototype::Fixed)) == std::unexpected(LayoutError::Unsized));
    const u64 size_limit = bits::mask(layout.int_spec(layout.size_type).size);
    CHECK(layout_of(array_of(int_type, size_limit)) == std::unexpected(LayoutError::TooLarge));
    CHECK(layout_of(array_of({array_of(int_type, size_limit / layout.int_t.size), {}}, 2)) ==
          std::unexpected(LayoutError::TooLarge));
  }
}

TEST_CASE("C record layout places and pads members",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:unit][arch:*]") {
  using namespace pepp::tc;
  using namespace pepp::tc::c;

  for (const auto &layout : {pep10_data_layout(), rv32_data_layout()}) {
    CAPTURE(layout.arch);
    CompileContext ctx(layout);
    auto &types = ctx.types();
    auto &builtins = ctx.builtin_types();
    const QualifiedType char_type{builtins.get(BuiltinKind::Char), {}}, int_type{builtins.get(IntKind::Int), {}};
    const auto chars = [&](u64 count) { return QualifiedType{*types.array_of(char_type, count), {}}; };
    const u64 int_size = layout.int_t.size;

    auto *struct_record = types.make_record(StructOrUnion::Struct, {});
    CHECK(object_layout(struct_record, layout) == std::unexpected(LayoutError::Unsized));
    const Member struct_members[]{{{}, char_type}, {{}, int_type}, {{}, char_type}};
    REQUIRE(types.complete_record(*struct_record, struct_members));
    CHECK(struct_record->members()[0].offset == 0u);
    CHECK(struct_record->members()[1].offset == int_size);
    CHECK(struct_record->members()[2].offset == 2 * int_size);
    CHECK(object_layout(struct_record, layout) == ObjectLayout{3 * int_size, layout.int_t.align});

    auto *union_record = types.make_record(StructOrUnion::Union, {});
    const Member union_members[]{{{}, chars(3)}, {{}, int_type}};
    REQUIRE(types.complete_record(*union_record, union_members));
    CHECK(union_record->members()[1].offset == 0u);
    CHECK(object_layout(union_record, layout) == ObjectLayout{4, layout.int_t.align});

    auto *bit_int_record = types.make_record(StructOrUnion::Struct, {});
    const Member bit_int_members[]{{{}, int_type}, {{}, {builtins.get(BitIntType{48, true}), {}}}, {{}, char_type}};
    REQUIRE(types.complete_record(*bit_int_record, bit_int_members));
    CHECK(bit_int_record->members()[1].offset == layout.llong_t.align);
    CHECK(bit_int_record->members()[2].offset == layout.llong_t.align + 8u);
    CHECK(object_layout(bit_int_record, layout) == ObjectLayout{2u * layout.llong_t.align + 8u, layout.llong_t.align});

    // A member of record type, as an anonymous member is, keeps its record's layout.
    auto *outer_record = types.make_record(StructOrUnion::Struct, {});
    const Member outer_members[]{{{}, char_type}, {{}, {struct_record, {}}}, {{}, char_type}};
    REQUIRE(types.complete_record(*outer_record, outer_members));
    CHECK(outer_record->members()[1].offset == int_size);
    CHECK(outer_record->members()[2].offset == 4 * int_size);

    // The three cases overflow size_t when adding a member's size, aligning its offset and padding the record.
    const u64 size_limit = bits::mask(layout.int_spec(layout.size_type).size);
    const std::pair<StructOrUnion, QualifiedType> overflows[]{
        {StructOrUnion::Struct, char_type}, {StructOrUnion::Struct, int_type}, {StructOrUnion::Union, int_type}};
    for (const auto &[kind, second] : overflows) {
      auto *huge = types.make_record(kind, {});
      const Member huge_members[]{{{}, chars(size_limit)}, {{}, second}};
      CHECK(types.complete_record(*huge, huge_members) == std::unexpected(LayoutError::TooLarge));
      CHECK_FALSE(huge->is_complete());
    }

    // A flexible array member adds no size, but its element's alignment pads the structure. Each expected size is also
    // the flexible member's offset.
    const QualifiedType flexible_chars{*types.array_of(char_type, std::nullopt), {}};
    const QualifiedType flexible_ints{*types.array_of(int_type, std::nullopt), {}};
    const std::pair<std::vector<Member>, ObjectLayout> flexible[]{
        {{{{}, int_type}, {{}, char_type}, {{}, flexible_ints}}, {2 * int_size, layout.int_t.align}},
        {{{{}, char_type}, {{}, flexible_chars}}, {1, 1}},
        {{{{}, char_type}, {{}, flexible_ints}}, {int_size, layout.int_t.align}}};
    for (const auto &[members, expected] : flexible) {
      auto *record = types.make_record(StructOrUnion::Struct, {});
      REQUIRE(types.complete_record(*record, members));
      CHECK(record->members().back().offset == expected.size);
      CHECK(object_layout(record, layout) == expected);
    }

    // rv32 follows the RISC-V psABI, and GCC 15.2 and Apple Clang 17 produce its expected values.
    const auto a = ctx.idents().intern("a"), b = ctx.idents().intern("b");
    const auto c = ctx.idents().intern("c"), d = ctx.idents().intern("d");
    const QualifiedType bool_type{builtins.get(BuiltinKind::Bool), {}};
    const QualifiedType long_type{builtins.get(IntKind::Long), {}};
    struct Placement {
      u64 offset;
      u16 bit_offset;
    };
    struct BitFieldCase {
      StructOrUnion kind;
      std::vector<Member> members;
      std::vector<Placement> placements;
      ObjectLayout record;
      u8 maximum_field_alignment = 0;
    };
    // Two bits narrower than int, so a following 4-bit field would cross a boundary.
    const auto wide = static_cast<u16>(8 * int_size - 2);
    const BitFieldCase bit_fields[]{
        {StructOrUnion::Struct,
         {{a, int_type, 3}, {b, int_type, 5}, {c, char_type}},
         {{0, 0}, {0, 3}, {1, 0}},
         {int_size, layout.int_t.align}},
        {StructOrUnion::Struct,
         {{a, int_type, wide}, {b, int_type, 4}},
         {{0, 0}, {int_size, 0}},
         {2 * int_size, layout.int_t.align}},
        // Any #pragma pack cap, even one above every alignment, lets the second field cross the boundary.
        {StructOrUnion::Struct,
         {{a, int_type, wide}, {b, int_type, 4}},
         {{0, 0}, {0, wide}},
         {2 * int_size, layout.int_t.align},
         16},
        {StructOrUnion::Struct,
         {{a, int_type, wide}, {b, int_type, 4}},
         {{0, 0}, {int_size - 1, 6}},
         {int_size + 1, 1},
         1},
        {StructOrUnion::Struct,
         {{c, char_type}, {{}, int_type, 0}, {d, char_type}},
         {{0, 0}, {int_size, 0}, {int_size, 0}},
         {int_size + 1, 1}},
        {StructOrUnion::Struct, {{c, char_type}, {{}, int_type, 3}}, {{0, 0}, {0, 8}}, {2, 1}},
        {StructOrUnion::Struct,
         {{a, int_type, 3}, {b, bool_type, 1}},
         {{0, 0}, {0, 3}},
         {int_size, layout.int_t.align}},
        // Pep/10 aligns long to half its size, so the second field crosses an alignment boundary there.
        {StructOrUnion::Struct,
         {{a, int_type, 3}, {b, long_type, 20}},
         {{0, 0}, {0, 3}},
         {layout.long_t.size, layout.long_t.align}},
        {StructOrUnion::Union, {{a, int_type, 3}, {b, char_type}}, {{0, 0}, {0, 0}}, {int_size, layout.int_t.align}}};
    for (const auto &[kind, members, placements, expected, maximum_field_alignment] : bit_fields) {
      auto *record = types.make_record(kind, {});
      REQUIRE(types.complete_record(*record, members, maximum_field_alignment));
      CHECK(object_layout(record, layout) == expected);
      for (std::size_t it = 0; it < placements.size(); ++it) {
        CAPTURE(it);
        CHECK(record->members()[it].offset == placements[it].offset);
        CHECK(record->members()[it].bit_offset == placements[it].bit_offset);
      }
    }

    // A cap of 1 lowers a member raised by an alignment specifier, but not a zero-width bit-field.
    auto *capped = types.make_record(StructOrUnion::Struct, {});
    const Member capped_members[]{{c, char_type}, {a, int_type}, {d, char_type, std::nullopt, 4}, {{}, int_type, 0},
                                  {b, char_type}};
    REQUIRE(types.complete_record(*capped, capped_members, 1));
    const u64 after_zero_width = bits::align_up(2 + int_size, layout.int_t.align);
    CHECK(capped->members()[1].offset == 1);
    CHECK(capped->members()[2].offset == 1 + int_size);
    CHECK(capped->members()[4].offset == after_zero_width);
    CHECK(capped->layout() == ObjectLayout{after_zero_width + 1, 1});

    const Member incomplete_members[]{{{}, {types.make_record(StructOrUnion::Struct, {}), {}}}};
    CHECK(types.complete_record(*types.make_record(StructOrUnion::Struct, {}), incomplete_members) ==
          std::unexpected(LayoutError::Unsized));
  }
}
