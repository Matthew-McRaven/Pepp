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
#include "core/compile/peephole/peephole_optimizer.hpp"
#include <algorithm>
#include <array>
#include <catch/catch.hpp>
#include "core/compile/ir_machine/line_empty.hpp"
#include "core/compile/ir_machine/line_symbol.hpp"

using namespace pepp::tc;
using pepp::core::symbol::Entry;

namespace {
enum : u8 { A = 1, B, C, D, E };

struct TestLine : public MachineIR {
  static constexpr int TYPE = static_cast<int>(MachineIR::Type::FirstUser);
  explicit TestLine(u8 opcode, u8 rd = 0, u8 rs1 = 0, u8 rs2 = 0) : opcode(opcode), rd(rd), rs1(rs1), rs2(rs2) {}
  int type() const override { return TYPE; }
  std::optional<u64> object_code_size(u64) const override { return size; }
  u8 opcode, rd, rs1, rs2;
  // Register masks, then a size in bytes.
  u8 read = 0, written = 0, size = 0;
  LineControlFlow control;
};

struct TestTarget {
  using Line = TestLine;
  using RegisterMask = u8;
  static u8 opcode(const MachineIR &line) {
    return line.type() == TestLine::TYPE ? static_cast<const TestLine &>(line).opcode : 0;
  }
  static u8 registers_read(const TestLine &line) { return line.read; }
  static u8 registers_written(const TestLine &line) { return line.written; }
  static LineControlFlow control_flow(const TestLine &line) { return line.control; }
};

// Counts the rewrites in rd.
template <u8 Opcode>
std::vector<PeepholeEdit<TestTarget>> replace_with(const PeepholeMatch<TestTarget> &match, asmb::Context &ctx) {
  return {{.index = 0, .replacement = ctx.make_line<TestLine>(Opcode, static_cast<u8>(match.lines[0]->rd + 1))}};
}

// Keeps the line's opcode and control flow, so that the copy of a return still returns.
template <u8 Read, u8 Size>
std::vector<PeepholeEdit<TestTarget>> replace_with_copy(const PeepholeMatch<TestTarget> &match, asmb::Context &ctx) {
  TestLine *line = ctx.make_line<TestLine>(match.lines[0]->opcode);
  line->control = match.lines[0]->control;
  line->read = Read;
  line->size = Size;
  return {{.index = 0, .replacement = line}};
}
} // namespace

TEST_CASE("PeepholeOptimizer rewrites lines, then matches the result",
          "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  asmb::Context ctx;
  u32 file_id = 0;
  const auto append = [&](MachineIR *line) {
    line->location.file = support::SourceFileID{++file_id};
    line->cfa_offset = file_id;
    line->insert<DebugScope>(ctx.arena(), support::DebugScopeID{file_id});
    ctx.append_line(line);
    return line;
  };
  MachineIR *line_a = append(ctx.make_line<TestLine>(A));
  MachineIR *first_b = append(ctx.make_line<TestLine>(B, 1, 2));
  append(ctx.make_line<TestLine>(C, 0, 0, 3));
  MachineIR *second_b = append(ctx.make_line<TestLine>(B));
  MachineIR *empty = append(ctx.make_line<EmptyLine>());
  MachineIR *second_c = append(ctx.make_line<TestLine>(C));
  MachineFunction *function = ctx.make_function(0);

  // The first A B C becomes A D, then A E. The empty line keeps the last B and C apart.
  const PeepholeOptimizer<TestTarget> optimizer({
      {"decline",
       {{B, C}},
       [](const PeepholeMatch<TestTarget> &, asmb::Context &) -> std::vector<PeepholeEdit<TestTarget>> { return {}; }},
      {"merge",
       {{B, C}},
       [](const PeepholeMatch<TestTarget> &match, asmb::Context &ctx) -> std::vector<PeepholeEdit<TestTarget>> {
         const TestLine &first = *match.lines[0], &second = *match.lines[1];
         return {{.index = 0, .replacement = ctx.make_line<TestLine>(D, first.rd, first.rs1, second.rs2)},
                 {.index = 1}};
       }},
      {"fold",
       {{A, D}},
       [](const PeepholeMatch<TestTarget> &match, asmb::Context &ctx) -> std::vector<PeepholeEdit<TestTarget>> {
         const TestLine &second = *match.lines[1];
         return {{.index = 1, .replacement = ctx.make_line<TestLine>(E, second.rd, second.rs1, second.rs2)}};
       }},
  });
  optimizer.run(*function, ctx);

  REQUIRE(function->lines.size() == 5);
  REQUIRE(function->lines[1]->type() == TestLine::TYPE);
  const auto *folded = static_cast<const TestLine *>(function->lines[1]);
  CHECK(function->lines[0] == line_a);
  CHECK(std::ranges::equal(function->lines.subspan(2), std::array{second_b, empty, second_c}));
  CHECK(folded->opcode == E);
  CHECK(std::array{folded->rd, folded->rs1, folded->rs2} == std::array<u8, 3>{1, 2, 3});
  CHECK(folded->location == first_b->location);
  CHECK(folded->cfa_offset == first_b->cfa_offset);
  CHECK(folded->typed_attribute<DebugScope>()->id == first_b->typed_attribute<DebugScope>()->id);
}

TEST_CASE("PeepholeOptimizer stops rules that undo each other", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  asmb::Context ctx;
  ctx.append_line(ctx.make_line<TestLine>(A));
  ctx.append_line(ctx.make_line<TestLine>(A));
  MachineFunction *function = ctx.make_function(0);
  const PeepholeOptimizer<TestTarget> optimizer(
      {{"A to B", {{A}}, replace_with<B>}, {"B to A", {{B}}, replace_with<A>}});
  optimizer.run(*function, ctx);
  REQUIRE(function->lines.size() == 2);
  const auto *first = static_cast<const TestLine *>(function->lines[0]);
  const auto *second = static_cast<const TestLine *>(function->lines[1]);
  CHECK(first->rd > 0);
  CHECK(second->rd == first->rd);
}

TEST_CASE("PeepholeOptimizer tells rules which registers are dead, and rejects unsafe rewrites",
          "[scope:core][scope:core.compile][kind:unit][arch:*][!throws]") {
  using enum ControlFlow;
  asmb::Context ctx;
  Entry *target = ctx.local_symbol();
  const auto append = [&](u8 opcode, u8 read, u8 written, ControlFlow flow = FallThrough,
                          const Entry *branch_target = nullptr) {
    TestLine *line = ctx.make_line<TestLine>(opcode);
    line->read = read;
    line->written = written;
    line->control.flow = flow;
    line->control.branch_target = branch_target;
    ctx.append_line(line);
    return line;
  };
  // Register 1 is live at the branch's target, so the rule drops only the second A.
  MachineIR *first_a = append(A, 0, 1);
  append(B, 0, 0, ConditionalBranch, target);
  append(C, 0, 0);
  append(A, 0, 1);
  append(B, 0, 0);
  append(C, 0, 0, Return);
  ctx.append_line(ctx.make_line<SymbolLine>(SymbolDeclaration(target)));
  append(0, 1, 0, Return);
  MachineFunction *function = ctx.make_function(0);

  const PeepholeOptimizer<TestTarget> drop_dead(
      {{"drop a dead A",
        {{A, B, C}},
        [](const PeepholeMatch<TestTarget> &match, asmb::Context &) -> std::vector<PeepholeEdit<TestTarget>> {
          if (!match.is_dead(1)) return {};
          else return {{.index = 0}};
        }}});
  drop_dead.run(*function, ctx);
  CHECK(function->lines.size() == 7);
  CHECK(function->lines[0] == first_a);

  const PeepholeOptimizer<TestTarget> adds_read({{"adds a read", {{C}}, replace_with_copy<1, 0>}});
  CHECK_THROWS_AS(adds_read.run(*function, ctx), std::logic_error);
  const PeepholeOptimizer<TestTarget> adds_byte({{"adds a byte", {{C}}, replace_with_copy<0, 1>}});
  CHECK_THROWS_AS(adds_byte.run(*function, ctx), std::logic_error);
}
