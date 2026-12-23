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

#include "core/compile/backend/pep10/lower_module.hpp"
#include <catch/catch.hpp>
#include <string>
#include <string_view>
#include <vector>
#include "core/compile/ir_ssa/pass_context.hpp"
#include "core/compile/ir_ssa/pass_manager.hpp"
#include "core/compile/ir_ssa/pass_pipeline.hpp"
#include "core/compile/observe/pass_log.hpp"
#include "selector_fixture.hpp"

TEST_CASE("Pep/10 module lowering", "[scope:core][scope:core.compile][kind:int][arch:pep10]") {
  // The result depends on every @table item, the stored byte, the call through @table, the jump table of @classify,
  // and an odd number of swaps in ^loop.
  constexpr std::string_view il = R"(@table = global <{ i16 5, i32 100000, i16 @twice }>
define @main() -> i16 {
^start:
  %buf = alloc 2 {align = 2} : (i16) -> i16
  store.i8 -3, %buf : (i16, i16) -> ()
  %x = load.s8 %buf : (i16) -> i16
  %n = load @table : (i16) -> i16
  %w = load @table+2 : (i16) -> i32
  %f = load @table+6 : (i16) -> i16
  %r = call %f(%w) : (i32) -> i32
  %lo = trunc %r : (i32) -> i16
  %high = shr %r, 16 : (i32, i16) -> i32
  %hi = trunc %high : (i32) -> i16
  jump ^loop(0, 0, %lo, %x)

^loop(%i: i16, %sum: i16, %p: i16, %q: i16):
  %more = cmp.slt %i, %n : (i16, i16) -> i16
  brif %more, ^body, ^done

^body:
  %c = call @classify(%i) : (i16) -> i16
  %double = add %sum, %sum : (i16, i16) -> i16
  %next = add %double, %c : (i16, i16) -> i16
  %j = add %i, 1 : (i16, i16) -> i16
  jump ^loop(%j, %next, %q, %p)

^done:
  %d = sub %p, %q : (i16, i16) -> i16
  %s = add %sum, %d : (i16, i16) -> i16
  %s = add %s, %hi : (i16, i16) -> i16
  ret %s
}
define @classify(%x: i16) -> i16 {
^start:
  switch %x, ^other, [0: ^zero, 1: ^one, 2: ^two, 3: ^three]
^zero:
  ret 100
^one:
  ret 200
^two:
  ret 300
^three:
  ret 400
^other:
  ret %x
}
define @twice(%x: i32) -> i32 {
^start:
  %r = add %x, %x : (i32, i32) -> i32
  ret %r
}
)";
  ssa::Module module;
  support::SourceFileTable sources;
  parse_module(il, module, sources);
  const i64 expected = ssa::run(module, "main").value().value.value();

  std::vector<Pass> passes = ssa::optimization_passes(ssa::OptimizationLevel::O1);
  for (const auto &more : {ssa::legalization_passes(module.layout), ssa::codegen_prepare_passes(module.layout)})
    passes.insert(passes.end(), more.begin(), more.end());
  observe::PassLog log;
  ssa::PassContext context(sources);
  ssa::run_passes(module, passes, log, context);

  AsmbContext ctx;
  Streamer<PepInstruction> streamer{ctx};
  backend::pep10::lower_module(module, streamer);
  const std::string text = context_source(ctx);
  CHECK(text.starts_with("         CALL    main\n         STWA    2,s\n         RET\n"));
  CHECK(run_main(text).a == static_cast<u16>(expected));
}
