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

#include "core/compile/ssa/verifier.hpp"
#include <array>
#include <catch/catch.hpp>
#include "core/compile/ssa/builder.hpp"

TEST_CASE("IL verifier", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  using namespace pepp::tc::ssa;

  // The reader rejects an undefined block, so only a Builder can make a jump to a block never placed.
  Module module;
  Function fn;
  Builder builder(fn);
  Block *start = builder.new_block(module.names.intern("start"));
  Block *unplaced = builder.new_block(module.names.intern("lost"));
  builder.place_jump(start, {JumpOp::Jump, {}, {BlockCall{unplaced}}});
  const auto errors = verify(fn, module);
  REQUIRE(errors.size() == 1);
  CHECK(errors[0].code == VerifierErrorCode::Block_Invalid);
  CHECK(errors[0].block == start);
  CHECK(errors[0].ins == 0);

  // The reader requires a block and a jump and creates the start block's parameters from the signature, so only a
  // Builder can break these rules.
  const auto codes = [&](const Function &function) {
    std::vector<VerifierErrorCode> ret;
    for (const VerifierError &error : verify(function, module)) ret.push_back(error.code);
    return ret;
  };
  using enum VerifierErrorCode;
  Function malformed;
  CHECK(codes(malformed) == std::vector{Block_Expected});

  std::array params{AbiParam{{Encoding::Bits, 16}}};
  malformed.signature.params = params;
  Builder malformed_builder(malformed);
  Block *entry = malformed_builder.new_block(module.names.intern("start"));
  malformed_builder.append_block_param(entry, ValueClass::I32);
  malformed_builder.place_jump(entry, {});
  CHECK(codes(malformed) == std::vector{Parameter_Mismatch, Jump_Expected});
  malformed.signature.params = {};
  CHECK(codes(malformed) == std::vector{Parameter_Count, Jump_Expected});

  // The reader gives each Call a call site with one argument per parameter and a result in the signature's class, and
  // uses a call site nowhere else. It also rejects a wrong operand count, a temporary with two classes and a predicate
  // that does not apply to its data type. Only a Builder can break these rules.
  Function caller;
  Builder caller_builder(caller);
  Block *body = caller_builder.new_block(module.names.intern("start"));
  const Ref result = caller_builder.new_tmp(ValueClass::I16);
  const Ref site = caller_builder.new_call_site({{}, {params, {}}});
  caller_builder.place({Op::Call, ValueClass::I16, {}, {undef}});
  caller_builder.place({Op::Call, ValueClass::I16, result, {undef, site}});
  caller_builder.place({Op::Add, ValueClass::I32, result, {undef}});
  caller_builder.place({{Op::Cmp, Predicate::Slt, {Encoding::Float, 64}}, ValueClass::I16, result, {undef, undef}});
  caller_builder.place({Op::Add, ValueClass::I16, result, {site, undef}});
  caller_builder.place_jump(body, {JumpOp::Trap});
  CHECK(codes(caller) == std::vector{CallSite_Invalid, CallArgument_Count, CallResult_Mismatch, Class_Mismatch,
                                     Operand_Count, Operation_Invalid, Value_Invalid});

  // The reader creates a temporary for each value name and accepts only a value name as a result, so only a Builder can
  // break these rules. The four errors come from a Con result, a call argument, a parameter and a ret value.
  Function dangling;
  Builder dangling_builder(dangling);
  Block *first = dangling_builder.new_block(module.names.intern("start"));
  Block *second = dangling_builder.new_block(module.names.intern("next"));
  const Ref missing = Ref::tmp(TmpID{9});
  std::array missing_args{missing};
  std::array jump_args{undef};
  const Ref dangling_site = dangling_builder.new_call_site({missing_args, {params, {}}});
  dangling_builder.place({Op::Copy, ValueClass::I16, undef, {undef}});
  dangling_builder.place({Op::Call, ValueClass::I16, {}, {undef, dangling_site}});
  dangling_builder.place_jump(first, {JumpOp::Jump, {}, {BlockCall{second, jump_args}}});
  dangling_builder.append_block_param(second, missing);
  dangling_builder.place_jump(second, {JumpOp::Ret, missing});
  CHECK(codes(dangling) == std::vector{Value_Invalid, Value_Invalid, Value_Invalid, Value_Invalid});
}
