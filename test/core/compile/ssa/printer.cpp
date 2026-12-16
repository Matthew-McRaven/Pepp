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
#include "core/compile/ssa/builder.hpp"
#include "core/compile/ssa/printer.hpp"

TEST_CASE("IL text form", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  using namespace pepp::tc::ssa;
  Module unit;
  Function fn;
  fn.name = unit.names.intern("f");
  Builder builder(fn);
  auto *start = builder.new_block(unit.names.intern("start"));
  auto *loop = builder.new_block(unit.names.intern("loop"));
  auto *done = builder.new_block(unit.names.intern("done"));
  auto *end = builder.new_block(unit.names.intern("end"));
  const Ref x = builder.new_tmp(ValueClass::I16, unit.names.intern("x"));
  const Ref second_x = builder.new_tmp(ValueClass::I16, unit.names.intern("x"));
  const Ref unnamed = builder.new_tmp(ValueClass::F64);
  const DataType word{Encoding::Bits, 16};

  builder.place({Operation::alloc(4), ValueClass::I16, x, {builder.get_con({i64{8}})}});
  builder.place({Operation{Op::Load, {Encoding::Signed, 8}}, ValueClass::I16, second_x, {x}});
  builder.place({Op::Load, ValueClass::I16, second_x, {x}});
  builder.place({Operation{Op::Cmp, Predicate::Slt, word}, ValueClass::I16, x, {second_x, undef}});
  builder.place({Op::Copy, ValueClass::F64, unnamed, {builder.get_con({0.1})}});
  builder.place({Op::Copy, ValueClass::F32, unnamed, {builder.get_con({1.5f})}});
  const Ref address = builder.get_con({SymbolAddress{unit.names.intern("a"), 2}});
  builder.place({Operation{Op::Store, word}, ValueClass::I16, {}, {Ref::integer(-3), address}});
  std::array call_args{x, Ref::integer(2)};
  std::array call_params{AbiParam{word}, AbiParam{word}};
  builder.set_current_location({pepp::tc::support::SourceFileID{1}, pepp::tc::support::Location{2, 4}});
  builder.place({Op::Call, ValueClass::I16, x, {address, builder.new_call_site({call_args, {call_params, {word}}})}});
  builder.set_current_location({});
  std::array x_args{x};
  builder.place_jump(start, {JumpOp::Jump, {}, {BlockCall{loop, x_args}}});

  std::array i_args{builder.append_block_param(loop, ValueClass::I16, unit.names.intern("i"))};
  builder.place_jump(loop, {JumpOp::Brif, x, {BlockCall{loop, i_args}, BlockCall{done}}});
  builder.place_jump(done, {JumpOp::Jump, {}, {BlockCall{end}}});
  builder.place_jump(end, {JumpOp::Ret, x});

  CHECK(to_string(fn, unit) == "function $f() {\n"
                               "@start\n"
                               "\t%x =i16 alloc4 8\n"
                               "\t%x.2 =i16 load.s8 %x\n"
                               "\t%x.2 =i16 load %x\n"
                               "\t%x =i16 cmp.slt.i16 %x.2, UNDEF\n"
                               "\t%.3 =f64 copy d_0.1\n"
                               "\t%.3 =f32 copy s_1.5\n"
                               "\tstore.i16 -3, $a+2\n"
                               "\t%x =i16 call $a+2, (%x, 2) loc(1:3:5)\n"
                               "\tjump @loop(%x)\n"
                               "@loop(%i)\n"
                               "\tbrif %x, @loop(%i), @done\n"
                               "@done\n"
                               "@end\n"
                               "\tret %x\n"
                               "}\n");

  // The printer omits a JumpOp::Jump only if it targets the next block and passes no arguments.
  end->jump = {JumpOp::Jump, {}, {BlockCall{loop, x_args}}};
  CHECK(to_string(fn, unit).ends_with("@end\n\tjump @loop(%x)\n}\n"));
}
