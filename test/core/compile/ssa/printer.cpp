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
#include <array>
#include <bit>
#include "core/compile/ssa/builder.hpp"
#include "core/compile/ssa/printer.hpp"

TEST_CASE("IL text form", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  using namespace pepp::tc::ssa;
  Module unit;
  pepp::tc::support::SourceFileTable sources;
  const auto file = sources.find_or_add("f.c");
  const DataType word{Encoding::Bits, 16};
  const DataType byte{Encoding::Signed, 8};
  std::array params{AbiParam{byte}};
  Function fn;
  fn.name = unit.names.intern("f");
  fn.section = {unit.names.intern(".text.f"), unit.names.intern("ax")};
  fn.signature = {params, {word}, true};
  Builder builder(fn);
  auto *start = builder.new_block(unit.names.intern("start"));
  auto *loop = builder.new_block(unit.names.intern("loop"));
  auto *done = builder.new_block(unit.names.intern("loop"));
  auto *end = builder.new_block({});
  const Ref c = builder.append_block_param(start, ValueClass::I16, unit.names.intern("c"));
  const Ref x = builder.new_tmp(ValueClass::I16, unit.names.intern("x"));
  const Ref second_x = builder.new_tmp(ValueClass::I16, unit.names.intern("x"));
  const Ref y = builder.new_tmp(ValueClass::I16, unit.names.intern("y"));
  const Ref less = builder.new_tmp(ValueClass::I16, unit.names.intern("less"));
  const Ref wide = builder.new_tmp(ValueClass::F64);
  const Ref single = builder.new_tmp(ValueClass::F32);
  const Ref r = builder.new_tmp(ValueClass::I16, unit.names.intern("r"));

  builder.set_current_location({file, pepp::tc::support::Location{2, 4}});
  builder.place({Operation::alloc(2), ValueClass::I16, x, {builder.get_con({i64{8}})}});
  builder.set_current_location({});
  builder.place({Operation{Op::Load, byte}, ValueClass::I16, second_x, {x}});
  builder.place({Op::Load, ValueClass::I16, y, {x}});
  builder.place({Operation{Op::Cmp, Predicate::Slt, word}, ValueClass::I16, less, {second_x, undef}});
  builder.place({Op::Copy, ValueClass::F64, wide, {builder.get_con({0.1})}});
  builder.place({Op::Copy, ValueClass::F32, single, {builder.get_con({std::bit_cast<float>(u32{0x7fc00001})})}});
  const Ref address = builder.get_con({SymbolAddress{unit.names.intern("a"), 2}});
  builder.place({Operation{Op::Store, word}, ValueClass::I16, {}, {Ref::integer(-3), address}});
  const Ref callee = builder.get_con({SymbolAddress{unit.names.intern("g-1")}});
  std::array call_args{c, Ref::integer(2)};
  std::array call_params{AbiParam{byte}, AbiParam{word}};
  builder.place({Op::Call, ValueClass::I16, r, {callee, builder.new_call_site({call_args, {call_params, {word}}})}});
  std::array r_args{r};
  builder.place_jump(start, {JumpOp::Jump, {}, {BlockCall{loop, r_args}}});

  std::array i_args{builder.append_block_param(loop, ValueClass::I16, unit.names.intern("i"))};
  builder.place_jump(loop, {JumpOp::Brif, less, {BlockCall{loop, i_args}, BlockCall{done}}});
  builder.place_jump(done, {JumpOp::Jump, {}, {BlockCall{end}}});
  builder.place_jump(end, {JumpOp::Ret, r});

  const auto layout = pepp::tc::c::pep10();
  const std::string_view expected =
      R"(define internal @f(%c: s8, ...) -> i16 attributes {section = ".text.f", section_flags = "ax"} {
^start:
  %x = alloc 8 {align = 2, loc = ["f.c", 3, 5]} : (i16) -> i16
  %x.1 = load.s8 %x : (i16) -> i16
  %y = load %x : (i16) -> i16
  %less = cmp.slt %x.1, undef : (i16, i16) -> i16
  %0 = copy 0.1 : (f64) -> f64
  %1 = copy NaN:0x1 : (f32) -> f32
  store -3, @a+2 : (i16, i16) -> ()
  %r = call @"g-1"(%c, 2) : (s8, i16) -> i16
  jump ^loop(%r)

^loop(%i: i16):
  brif %less, ^loop(%i), ^loop.1

^loop.1:
  jump ^bb0

^bb0:
  ret %r
}
)";
  CHECK(to_string(fn, unit, sources, layout) == expected);

  fn.linkage = Linkage::External;
  CHECK(to_string(fn, unit, sources, layout).starts_with("define @f("));
}
