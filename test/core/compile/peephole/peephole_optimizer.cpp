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

using namespace pepp::tc;

namespace {
enum : u8 { A = 1, B, C, D, E };

struct TestLine : public MachineIR {
  static constexpr int TYPE = static_cast<int>(MachineIR::Type::FirstUser);
  explicit TestLine(u8 opcode, u8 rd = 0, u8 rs1 = 0, u8 rs2 = 0) : opcode(opcode), rd(rd), rs1(rs1), rs2(rs2) {}
  int type() const override { return TYPE; }
  u8 opcode, rd, rs1, rs2;
};

struct TestTarget {
  using Line = TestLine;
  static u8 opcode(const MachineIR &line) {
    return line.type() == TestLine::TYPE ? static_cast<const TestLine &>(line).opcode : 0;
  }
};

// Counts the rewrites in rd.
template <u8 Opcode>
std::vector<PeepholeEdit<TestTarget>> replace_with(const PeepholeMatch<TestTarget> &match, AsmbContext &ctx) {
  return {{.index = 0, .replacement = ctx.make_line<TestLine>(Opcode, static_cast<u8>(match.lines[0]->rd + 1))}};
}
} // namespace

TEST_CASE("PeepholeOptimizer rewrites lines, then matches the result",
          "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  AsmbContext ctx;
  u32 file_id = 0;
  const auto append = [&](MachineIR *line) {
    line->location.file = support::SourceFileID{++file_id};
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
       [](const PeepholeMatch<TestTarget> &, AsmbContext &) -> std::vector<PeepholeEdit<TestTarget>> { return {}; }},
      {"merge",
       {{B, C}},
       [](const PeepholeMatch<TestTarget> &match, AsmbContext &ctx) -> std::vector<PeepholeEdit<TestTarget>> {
         const TestLine &first = *match.lines[0], &second = *match.lines[1];
         return {{.index = 0, .replacement = ctx.make_line<TestLine>(D, first.rd, first.rs1, second.rs2)},
                 {.index = 1}};
       }},
      {"fold",
       {{A, D}},
       [](const PeepholeMatch<TestTarget> &match, AsmbContext &ctx) -> std::vector<PeepholeEdit<TestTarget>> {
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
}

TEST_CASE("PeepholeOptimizer stops rules that undo each other", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  AsmbContext ctx;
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
