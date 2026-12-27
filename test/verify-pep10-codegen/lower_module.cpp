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
  // and an odd number of swaps in ^loop. The back end does not place @thrice, so the program links only if inline
  // replaces the call.
  constexpr std::string_view il = R"(@table = global <{ i16 5, i32 100000, i16 @twice }>
@primes = available_externally constant <{ i16 2, i16 3 }>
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
  %t = call @thrice(%s) : (i16) -> i16
  ret %t
}
define available_externally @thrice(%x: i16) -> i16 {
^start:
  %double = add %x, %x : (i16, i16) -> i16
  %r = add %double, %x : (i16, i16) -> i16
  ret %r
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

  observe::PassLog log;
  ssa::PassContext context(sources);
  ssa::run_passes(module, ssa::default_passes(ssa::OptimizationLevel::O1, module.layout), log, context);

  // Lowers and checks the module, and returns the assembly.
  const auto lower = [&](const backend::pep10::CodeGenOptions &options) {
    AsmbContext ctx;
    Streamer<PepInstruction> streamer{ctx};
    DiagnosticTable diagnostics;
    backend::pep10::lower_module(diagnostics, module, streamer, options);
    REQUIRE(diagnostics.count() == 0);
    std::string text = context_source(ctx);
    CHECK(run_main(text).a == static_cast<u16>(expected));
    CHECK(!text.contains("thrice"));
    CHECK(!text.contains("primes"));
    return text;
  };
  using namespace bits;
  using enum backend::pep10::CodeGenOptimizations;
  CHECK(lower({.optimizations = ReorderBlocks | RemoveRedundantLoads | Peephole}).size() < lower({}).size());
}

TEST_CASE("Pep/10 unsupported input", "[scope:core][scope:core.compile][kind:int][arch:pep10]") {
  // The 2-byte return address and the 4-byte %wide bring the frame of @large_frame to 65536 bytes.
  constexpr std::string_view il = R"(form tac
@local = global <{ i16 1 }> {thread_local}
define @large_frame(%wide: i32) {
^start:
  %slot = alloc 65530 {align = 2} : (i16) -> i16
  ret
}
define @shift(%a: i16, %n: i16) -> i16 {
^start:
  %r = shl %a, %n : (i16, i16) -> i16
  ret %r
}
define @multiply(%a: i16, %b: i16) -> i16 {
^start:
  %r = mul %a, %b : (i16, i16) -> i16
  ret %r
}
define @supported() {
^start:
  ret
}
define @call_stack() {
^start:
  %slot = alloc 2 {align = 2} : (i16) -> i16
  call %slot() : () -> ()
  ret
}
define @wide_switch(%x: i32) {
^start:
  switch %x, ^done, [1: ^done]
^done:
  ret
}
define @large_switch(%x: i16) {
^start:
  switch %x, ^done, [-1: ^done, 32767: ^done]
^done:
  ret
}
)";
  ssa::Module module;
  support::SourceFileTable sources;
  parse_module(il, module, sources);
  AsmbContext ctx;
  Streamer<PepInstruction> streamer{ctx};
  DiagnosticTable diagnostics;
  backend::pep10::lower_module(diagnostics, module, streamer);
  std::vector<std::string> messages;
  for (const auto &[where, diagnostic] : diagnostics) messages.push_back(diagnostic.message);
  CHECK(messages == std::vector<std::string>{
                        "in function 'large_frame': stack frame size (65536) exceeds limit (65535)",
                        "in function 'shift': a shift by a variable count is not supported",
                        "in function 'multiply': the operation mul is not supported",
                        "in function 'call_stack': a call to a stack address is not supported",
                        "in function 'wide_switch': a switch on a wide value is not supported",
                        "in function 'large_switch': a jump table of over 32768 entries is not supported",
                        "thread storage of 'local' is not supported",
                    });
}
