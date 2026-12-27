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

#include "core/compile/ir_ssa/verifier.hpp"
#include <array>
#include <catch/catch.hpp>
#include "./parse_function.hpp"
#include "core/compile/ir_ssa/builder.hpp"
#include "core/langs/ssa/printer.hpp"

namespace {
using namespace pepp::tc::ssa;

// Returns the code of each error reported by verify().
std::vector<VerifierErrorCode> error_codes(const Function &function, const Module &module) {
  std::vector<VerifierErrorCode> ret;
  for (const VerifierError &error : verify(function, module)) ret.push_back(error.code);
  return ret;
}
} // namespace

TEST_CASE("IL verifier", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  using enum VerifierErrorCode;

  // The reader rejects an undefined block, so only a Builder can make a jump to a block never placed.
  Module module;
  Function fn;
  Builder builder(fn);
  Block *start = builder.new_block(module.names.intern("start"));
  Block *unplaced = builder.new_block(module.names.intern("lost"));
  builder.switch_to_block(start);
  builder.place_jump({JumpOp::Jump, {}, {BlockCall{unplaced}}});
  const auto errors = verify(fn, module);
  REQUIRE(errors.size() == 1);
  CHECK(errors[0].code == Block_Invalid);
  const auto &jump_point = std::get<ProgramPoint>(errors[0].subject);
  CHECK(jump_point.block == start);
  CHECK(jump_point.index == 0);

  const pepp::tc::support::SourceFileTable sources;
  CHECK(to_string(fn, module, sources).contains("jump <<UNLINKED BLOCK>>\n"));

  // The reader rejects a data type that fails is_valid(), so only a DataDefinition built by hand can hold one.
  std::array items{DataItem{DataValue{{Encoding::Bits, 9}, Con{i64{0}}}}};
  DataDefinition data;
  data.items = items;
  const auto data_errors = verify(data, module);
  REQUIRE(data_errors.size() == 1);
  CHECK(data_errors[0].code == DataType_Invalid);

  // The parser rejects a redefined symbol, so only a Module built by hand can hold one.
  Module redefined;
  const auto symbol = redefined.names.intern("x");
  redefined.declarations.push_back({.name = symbol});
  redefined.data.push_back({.name = symbol, .items = items});
  const auto module_errors = verify(redefined);
  REQUIRE(module_errors.size() == 2);
  CHECK(module_errors[0].code == DataType_Invalid);
  CHECK(module_errors[1].code == Symbol_Redefined);
  CHECK(module_errors[1].argument == "x");

  // The reader requires a block and a jump and creates the start block's parameters from the signature, so only a
  // Builder can break these rules.
  Function malformed;
  CHECK(error_codes(malformed, module) == std::vector{Block_Expected});

  std::array params{AbiParam{{Encoding::Bits, 16}}};
  malformed.signature.params = params;
  Builder malformed_builder(malformed);
  Block *entry = malformed_builder.new_block({});
  malformed_builder.append_block_param(entry, ValueClass::I32);
  malformed_builder.switch_to_block(entry);
  malformed_builder.place_jump({});
  CHECK(error_codes(malformed, module) == std::vector{Parameter_Mismatch, Jump_Expected});
  // An unnamed block quotes the printer's label, bb0.
  CHECK(verify(malformed, module)[1].argument == "bb0");
  malformed.signature.params = {};
  CHECK(error_codes(malformed, module) == std::vector{Parameter_Count, Jump_Expected});
  std::array odd_params{AbiParam{{Encoding::Bits, 9}}};
  malformed.signature.params = odd_params;
  CHECK(error_codes(malformed, module) == std::vector{DataType_Invalid, Parameter_Mismatch, Jump_Expected});

  // The reader gives each Call a call site with one argument per parameter and a result in the signature's class, and
  // uses a call site nowhere else. It gives the class None to exactly the instructions without a result. It also
  // rejects a wrong operand count, a temporary with two classes and a predicate that does not apply to its data type.
  // Only a Builder can break these rules.
  Function caller;
  Builder caller_builder(caller);
  Block *body = caller_builder.new_block(module.names.intern("start"));
  const Ref result = caller.new_tmp(ValueClass::I16);
  const Ref site = caller_builder.new_call_site({{}, {params, {}}});
  caller_builder.switch_to_block(body);
  caller_builder.place({Op::Call, ValueClass::I16, {}, {undef}});
  caller_builder.place({Op::Call, ValueClass::I16, result, {undef, site}});
  caller_builder.place({Op::Add, ValueClass::I32, result, {undef}});
  caller_builder.place({{Op::Cmp, Predicate::Slt, {Encoding::Float, 64}}, ValueClass::I16, result, {undef, undef}});
  caller_builder.place({Op::Add, ValueClass::I16, result, {site, undef}});
  // The verifier rejects a blit of size 0 and a blit with a non-pointer operand.
  const Ref i32_tmp = caller.new_tmp(ValueClass::I32);
  caller_builder.place({Operation::blit(0), ValueClass::None, {}, {undef, undef}});
  caller_builder.place({Operation::blit(4), ValueClass::None, {}, {i32_tmp, undef}});
  // Only a Builder can place a load without a data type, which the verifier accepts.
  const auto x = module.names.intern("x");
  const Ref address = caller.new_tmp(ValueClass::I16, x), loaded = caller.new_tmp(ValueClass::I16, x);
  caller_builder.place({Op::Load, ValueClass::I16, loaded, {address}});
  caller_builder.place_jump({JumpOp::Trap});
  CHECK(error_codes(caller, module) ==
        std::vector{Result_Count, CallSite_Invalid, CallArgument_Count, CallResult_Mismatch, Class_Mismatch,
                    Operand_Count, Operation_Invalid, Value_Invalid, Operation_Invalid, Operand_Mismatch});
  // An unnamed temporary quotes the printer's number, 0.
  CHECK(verify(caller, module)[4].argument == "0");
  const auto caller_text = to_string(caller, module, sources);
  CHECK(caller_text.contains("call undef : (<<UNKNOWN SSA VALUE>>) -> i16\n"));
  CHECK(caller_text.contains("  %x = load %x.1 : (i16) -> i16\n"));

  // The reader creates a temporary for each value name and accepts only a value name as a result, so only a Builder can
  // break these rules. The four errors come from a Con result, a call argument, a parameter and a ret value.
  Function dangling;
  Builder dangling_builder(dangling);
  Block *first = dangling_builder.new_block(module.names.intern("start"));
  // The printer adds a suffix to a repeated name.
  Block *second = dangling_builder.new_block(module.names.intern("start"));
  const Ref missing = Ref::tmp(TmpID{9});
  // The second argument names the call site that lists it, which gets CallID 1.
  std::array missing_args{missing, Ref::call(CallID{1})};
  const Ref dangling_site = dangling_builder.new_call_site({missing_args, {params, {}}});
  Ins copy{Op::Copy, ValueClass::I16, undef, {undef}};
  copy.set_location(SourceLocationID{9});
  // Location 1 has an invalid file ID, which no table contains.
  dangling.locations.push_back({});
  Ins call{Op::Call, ValueClass::None, {}, {undef, dangling_site}};
  call.set_location(SourceLocationID{1});
  dangling_builder.switch_to_block(first);
  dangling_builder.place(copy);
  dangling_builder.place(call);
  dangling_builder.place_jump({JumpOp::Jump, {}, {BlockCall{second, {undef}}}});
  dangling_builder.append_block_param(second, missing);
  dangling_builder.switch_to_block(second);
  dangling_builder.place_jump({JumpOp::Ret, missing});
  CHECK(error_codes(dangling, module) == std::vector{Value_Invalid, Value_Invalid, Value_Invalid, Value_Invalid});
  const auto text = to_string(dangling, module, sources);
  CHECK(text.contains("^start.1(<<UNKNOWN SSA VALUE>>: <<NULL TYPE>>):\n"));
  CHECK(text.contains("copy undef {loc = <<NULL VALUE>>} : (i16) -> i16\n"));
  CHECK(
      text.contains("call undef(<<UNKNOWN SSA VALUE>>, <<UNKNOWN SSA VALUE>>) {loc = <<NULL VALUE>>} : (i16) -> ()\n"));

  // verify_ssa() reports nothing for the %d in ^dead, since the block is unreachable.
  Module parsed;
  pepp::tc::support::SourceFileTable parsed_sources;
  const Function &broken = parse_function(R"(define @f(%c: i32) -> i32 {
^start:
  %a = add %a, %b : (i32, i32) -> i32
  %b = copy 1 : (i32) -> i32
  %r = copy 2 : (i32) -> i32
  %r = copy 3 : (i32) -> i32
  brif %c, ^then, ^end

^then:
  %d = copy 4 : (i32) -> i32
  jump ^end

^end:
  ret %d

^dead:
  ret %d
}
)",
                                          parsed, parsed_sources);
  std::vector<std::string> messages;
  for (const VerifierError &error : verify_ssa(broken, parsed))
    messages.push_back(to_string(error.code, error.argument));
  CHECK(messages == std::vector{to_string(Definition_Repeated, "r"), to_string(Use_NotDominated, "a"),
                                to_string(Use_NotDominated, "b"), to_string(Use_NotDominated, "d")});
  const auto definition_errors = verify_definitions(broken, parsed);
  REQUIRE(definition_errors.size() == 1);
  CHECK(to_string(definition_errors[0].code, definition_errors[0].argument) == messages[0]);

  // The reader rejects an undefined value, so only a Builder can produce one.
  Function undefined_use;
  undefined_use.signature.result = params[0];
  Builder use_builder(undefined_use);
  Block *use_start = use_builder.new_block(module.names.intern("start"));
  use_builder.switch_to_block(use_start);
  use_builder.place_jump({JumpOp::Ret, undefined_use.new_tmp(ValueClass::I16)});
  const auto use_errors = verify_ssa(undefined_use, module);
  REQUIRE(use_errors.size() == 1);
  CHECK(use_errors[0].code == Value_Undefined);

  Module tac_module;
  const Function &tac = parse_function(R"(form tac
define @f(%n: i32) -> i32 {
^start:
  %r = copy %n : (i32) -> i32
  %r = add %r, 1 : (i32, i32) -> i32
  brif cmp.eq %r, %n : (i32, i32), ^done, ^done

^done:
  ret %r
}
)",
                                       tac_module, parsed_sources);
  CHECK(verify_tac(tac, tac_module).empty());
  const auto ssa_errors = verify_ssa(tac, tac_module);
  REQUIRE(ssa_errors.size() == 1);
  CHECK(ssa_errors[0].code == Definition_Repeated);
  tac_module.form = IlForm::General;
  const auto general_errors = verify(tac, tac_module);
  REQUIRE(general_errors.size() == 1);
  CHECK(general_errors[0].code == Comparison_Unexpected);
  Module loop_module;
  const Function &loop = parse_function(R"(define @f() -> i32 {
^start:
  jump ^loop(0)

^loop(%i: i32):
  %p = alloc 4 {align = 2} : (i16) -> i16
  ret %i
}
)",
                                        loop_module, parsed_sources);
  const auto tac_errors = verify_tac(loop, loop_module);
  REQUIRE(tac_errors.size() == 2);
  CHECK(block_of(tac_errors[0].subject) == loop.blocks[1]);
  CHECK(to_string(tac_errors[0].code, tac_errors[0].argument) == to_string(Parameter_Unexpected, "i"));
  CHECK(tac_errors[1].code == Alloc_Dynamic);

  std::array<Field, 1> leaf{Field{DataType{Encoding::Bits, 8}}};
  module.types.push_back({.name = module.names.intern("leaf"), .fields = leaf});
  // A field needs a Bits or Float data type, an earlier type and at least one element.
  std::array<Field, 4> fields{Field{DataType{Encoding::Bits, 9}}, Field{TypeID{1}},
                              Field{DataType{Encoding::Bits, 8}, 0}, Field{TypeID{2}}};
  module.types.push_back({.name = module.names.intern("malformed"), .fields = fields});
  CHECK(verify(TypeID{1}, module).empty());
  const auto type_errors = verify(TypeID{2}, module);
  REQUIRE(type_errors.size() == 3);
  CHECK(type_errors[0].code == DataType_Invalid);
  CHECK(type_errors[1].code == FieldCount_Invalid);
  CHECK(type_errors[2].code == FieldType_Invalid);
  CHECK(std::get<FieldSite>(type_errors[2].subject).index == 3);

  Function callee;
  Builder callee_builder(callee);
  callee_builder.switch_to_block(callee_builder.new_block({}));
  callee_builder.place_jump({JumpOp::Ret, undef});
  // A result's aggregate must be a type of the module, and the data type must be as wide as a pointer.
  const DataType pointer = pointer_type(module.layout);
  callee.signature.result = AbiParam{pointer, ArgumentPurpose::Normal, TypeID{3}};
  CHECK(error_codes(callee, module) == std::vector{Aggregate_Invalid});
  callee.signature.result.aggregate = TypeID{1};
  CHECK(error_codes(callee, module).empty());
  callee.signature.result.type = DataType{Encoding::Bits, 8};
  CHECK(error_codes(callee, module) == std::vector{Aggregate_Mismatch});
  // A byval parameter must have an aggregate. The start block has no parameter for it, which verify lists second.
  callee.signature.result = AbiParam{pointer};
  std::array byval_params{AbiParam{pointer, ArgumentPurpose::StructArgument}};
  callee.signature.params = byval_params;
  CHECK(error_codes(callee, module) == std::vector{Aggregate_Expected, Parameter_Count});
}

TEST_CASE("IL verifier rejects unused jump fields", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  using enum VerifierErrorCode;

  // The reader sets only the fields a jump's op uses, so only a Builder can set an unused field.
  Module module;
  Function function;
  Builder builder(function);
  Block *source = builder.new_block({});
  Block *target = builder.new_block({});
  builder.switch_to_block(source);
  builder.place_jump({JumpOp::Jump, {}, {BlockCall{target}}});
  builder.switch_to_block(target);
  builder.place_jump({JumpOp::Trap});
  CHECK(error_codes(function, module).empty());
  const pepp::tc::support::SourceFileTable sources;
  const auto text = [&] { return to_string(function, module, sources); };
  source->jump.arg = undef;
  CHECK(error_codes(function, module) == std::vector{Operand_Count});
  CHECK(text().contains("  jump undef, ^bb1\n"));
  source->jump.arg = {};
  source->jump.targets.push_back({target});
  CHECK(error_codes(function, module) == std::vector{Operand_Count});
  CHECK(text().contains("  jump ^bb1, [<<NULL VALUE>>: ^bb1]\n"));
  source->jump = {.op = JumpOp::Jump, .targets = {{target}}, .case_values = {1}};
  CHECK(text().contains("  jump ^bb1, [1: <<UNLINKED BLOCK>>]\n"));
  source->jump = {.op = JumpOp::Ret, .rhs = undef};
  CHECK(text().contains("  ret <<NULL VALUE>>, undef\n"));
  source->jump = {.op = JumpOp::Brif, .arg = undef, .targets = {{target}}};
  CHECK(text().contains("  brif undef, ^bb1, <<UNLINKED BLOCK>>\n"));
  source->jump = {.op = JumpOp::Brif, .comparison = Op::Cmp};
  CHECK(text().contains("  brif cmp.<<NULL VALUE>> : (), <<UNLINKED BLOCK>>, <<UNLINKED BLOCK>>\n"));
  source->jump = {};
  CHECK(text().contains("  <<NULL VALUE>>\n"));
  // The block is listed twice, so verify() returns before checking jumps.
  function.blocks.push_back(source);
  CHECK(error_codes(function, module) == std::vector{BlockID_Invalid});
  function.blocks.back() = nullptr;
  CHECK(error_codes(function, module) == std::vector{Block_Invalid});
  CHECK(text().ends_with("  trap\n\n<<UNLINKED BLOCK>>\n}\n"));
}

TEST_CASE("IL verifier checks the cases of a switch", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  using enum VerifierErrorCode;

  // The reader runs the verifier, so edit an accepted function to break each rule.
  Module module;
  pepp::tc::support::SourceFileTable sources;
  Function &fn = parse_function(R"(define @f(%x: i16, %y: f32) {
^start:
  switch %x, ^a(%x), [1: ^a(%x), -5: ^a(%x)]

^a(%v: i16):
  trap
}
)",
                                module, sources);
  Jump &jump = fn.start()->jump;
  CHECK(error_codes(fn, module).empty());
  // A value is valid if it fits the class as a signed or unsigned integer.
  jump.case_values = {-32768, 65535};
  CHECK(error_codes(fn, module).empty());
  jump.case_values = {65536, 1};
  CHECK(error_codes(fn, module) == std::vector{CaseValue_Invalid});
  jump.case_values = {-1, 65535};
  CHECK(error_codes(fn, module) == std::vector{CaseValue_Repeated});
  jump.case_values = {1, 2};
  jump.targets[2].args.clear();
  CHECK(error_codes(fn, module) == std::vector{Argument_Count});
  jump.targets[2].args.push_back(jump.arg);
  jump.arg = Ref::tmp(fn.start()->params[1]);
  CHECK(error_codes(fn, module) == std::vector{SwitchValue_Mismatch});
  jump.arg = Ref::tmp(fn.start()->params[0]);
  jump.case_values.pop_back();
  CHECK(error_codes(fn, module) == std::vector{Operand_Count});
}
