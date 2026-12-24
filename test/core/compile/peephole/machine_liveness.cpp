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
#include "core/compile/peephole/machine_liveness.hpp"
#include <catch/catch.hpp>
#include "core/compile/ir_machine/line_dot.hpp"
#include "core/compile/ir_machine/line_symbol.hpp"
#include "core/langs/asmb/context.hpp"

using namespace pepp::tc;
using pepp::core::symbol::Entry;

namespace {
struct TestLine : public MachineIR {
  static constexpr int TYPE = static_cast<int>(MachineIR::Type::FirstUser);
  TestLine(u8 read, u8 written, ControlFlow flow, const Entry *target, const Entry *table)
      : read(read), written(written), flow(flow), target(target), table(table) {}
  int type() const override { return TYPE; }
  u8 read, written;
  ControlFlow flow;
  const Entry *target, *table;
};

struct TestTarget {
  using Line = TestLine;
  using RegisterMask = u8;
  static u8 registers_read(const TestLine &line) { return line.read; }
  static u8 registers_written(const TestLine &line) { return line.written; }
  static ControlFlow control_flow(const TestLine &line) { return line.flow; }
  static const Entry *branch_target(const TestLine &line) { return line.target; }
  static Operand operand(const TestLine &) { return {}; }
  static const Entry *jump_table(const TestLine &line) { return line.table; }
};
} // namespace

TEST_CASE("MachineLiveness propagates live registers across branches to a fixed point",
          "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  using enum ControlFlow;
  AsmbContext ctx;
  Entry *loop = ctx.local_symbol(), *nested = ctx.local_symbol(), *done = ctx.local_symbol();
  Entry *table = ctx.local_symbol(), *first = ctx.local_symbol(), *second = ctx.local_symbol();
  const auto label = [&](Entry *entry) { ctx.append_line(ctx.make_line<SymbolLine>(SymbolDeclaration(entry))); };
  const auto append = [&](u8 read, u8 written, ControlFlow flow = FallThrough, const Entry *target = nullptr,
                          const Entry *jump_table = nullptr) {
    ctx.append_line(ctx.make_line<TestLine>(read, written, flow, target, jump_table));
  };
  const auto word = [&](const Entry *entry) {
    const SymbolReference reference{.target = {.symbol = entry}, .size = 2};
    ctx.append_line(ctx.make_line<DotLiteral>(DotLiteral::Which::Byte2, Argument{reference}));
  };
  append(0, 0);
  label(loop);
  append(1, 1);
  label(nested);
  append(0, 2 | 4);
  append(2, 0, ConditionalBranch, loop);
  append(0, 0, UnconditionalBranch, done);
  append(0, 0, UnconditionalBranch);
  append(0, 0, ConditionalBranch, nested);
  label(done);
  append(4, 0, Return);
  append(0, 0, UnconditionalBranch, nullptr, table);
  label(table);
  word(first);
  word(second);
  label(first);
  append(8, 0, Return);
  label(second);
  append(16, 0, Return);
  append(0, 0);

  const MachineLiveness<TestTarget> liveness(ctx.lines());
  CHECK(liveness.live_after(0) == 1);     // Passes through the label, from a line that reads and writes register 1.
  CHECK(liveness.live_after(2) == 1);     // The next instruction overwrites registers 2 and 4.
  CHECK(liveness.live_after(4) == 7);     // Register 1 is live here only through the back edge.
  CHECK(liveness.live_after(5) == 5);     // Joins the sets at the branch target and the next line.
  CHECK(liveness.live_after(6) == 4);     // An unconditional branch keeps only its target's set.
  CHECK(liveness.live_after(7) == 0xFF);  // Unknown target.
  CHECK(liveness.live_after(8) == 5);     // Register 1 arrives through two back edges, which takes three passes.
  CHECK(liveness.live_after(10) == 0);    // Return.
  CHECK(liveness.live_after(11) == 24);   // Joins the sets at the labels in the table.
  CHECK(liveness.live_after(12) == 0xFF); // Every register is live before data.
  CHECK(liveness.live_after(19) == 0xFF); // Control runs past the last line.
  CHECK(liveness.live_after(*ctx.lines()[11], 0) == 0xFF); // Treats a jump through a table as an unknown target.
}
