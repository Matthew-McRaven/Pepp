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
#include "core/compile/ir_ssa/verifier.hpp"
#include "lower.hpp"

using namespace c_lower_test;

TEST_CASE("C lowering branches for if and loops",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:int][arch:pep10]") {
  CompileContext ctx(pep10_data_layout());
  ssa::Module module;
  lower_source(ctx,
               "int w(int c) { while (c) { if (c > 2) continue; if (c < 0) break; c = c - 1; } return c; }\n"
               "int g(int a) { int r; if (a) r = 1; else r = 2; return r; }\n"
               "int s(int n) { int t = 0; for (int i = 0; i < n; i = i + 1) { if (i > 2) continue; t = t + i; }\n"
               "  return t; }\n"
               "int f(int c) { for (;;) { if (c) break; c = c + 1; } return c; }\n"
               "int d(int c) { do { if (c > 2) continue; c = c - 1; } while (c); return c; }\n"
               "int l(int n) { int s = 0; top: if (n <= 0) goto done; s += n; n -= 1; goto top;\n"
               "  done: return s; }\n"
               "int keep(void) { volatile int x = 1; (void)x; return x; }\n"
               "int comma(int a, int b) { for (; a; ++a, ++b) {} return (++a, b); }\n",
               module);
  REQUIRE(module.functions.size() == 8);
  for (const auto &fn : module.functions) CHECK(ssa::verify_ssa(*fn, module).empty());
  // 'continue' and the end of the body jump to the header, and 'break' jumps to the end block, which is entered last.
  // Only verify_ssa checks the 'else' in g and the 'for' without a condition or increment in f.
  CHECK(function_text(module, 0) == R"(define @w(%c: i16) -> i16 {
^bb0:
  %c.addr = alloc 2 {align = 2} : (i16) -> i16
  store %c, %c.addr : (i16, i16) -> ()
  jump ^bb1

^bb1:
  %0 = load %c.addr : (i16) -> i16
  brif %0, ^bb2, ^bb7

^bb2:
  %1 = load %c.addr : (i16) -> i16
  %2 = cmp.sgt %1, 2 : (i16, i16) -> i16
  brif %2, ^bb3, ^bb4

^bb3:
  jump ^bb1

^bb4:
  %3 = load %c.addr : (i16) -> i16
  %4 = cmp.slt %3, 0 : (i16, i16) -> i16
  brif %4, ^bb5, ^bb6

^bb5:
  jump ^bb7

^bb6:
  %5 = load %c.addr : (i16) -> i16
  %6 = sub %5, 1 : (i16, i16) -> i16
  store %6, %c.addr : (i16, i16) -> ()
  jump ^bb1

^bb7:
  %7 = load %c.addr : (i16) -> i16
  ret %7
}
)");

  // A 'continue' in the body jumps to the increment block, which jumps to the header. The entry block holds the
  // declaration of i.
  CHECK(function_text(module, 2) == R"(define @s(%n: i16) -> i16 {
^bb0:
  %n.addr = alloc 2 {align = 2} : (i16) -> i16
  %t = alloc 2 {align = 2} : (i16) -> i16
  %i = alloc 2 {align = 2} : (i16) -> i16
  store %n, %n.addr : (i16, i16) -> ()
  store 0, %t : (i16, i16) -> ()
  store 0, %i : (i16, i16) -> ()
  jump ^bb1

^bb1:
  %0 = load %i : (i16) -> i16
  %1 = load %n.addr : (i16) -> i16
  %2 = cmp.slt %0, %1 : (i16, i16) -> i16
  brif %2, ^bb2, ^bb6

^bb2:
  %3 = load %i : (i16) -> i16
  %4 = cmp.sgt %3, 2 : (i16, i16) -> i16
  brif %4, ^bb3, ^bb4

^bb3:
  jump ^bb5

^bb4:
  %5 = load %t : (i16) -> i16
  %6 = load %i : (i16) -> i16
  %7 = add %5, %6 : (i16, i16) -> i16
  store %7, %t : (i16, i16) -> ()
  jump ^bb5

^bb5:
  %8 = load %i : (i16) -> i16
  %9 = add %8, 1 : (i16, i16) -> i16
  store %9, %i : (i16, i16) -> ()
  jump ^bb1

^bb6:
  %10 = load %t : (i16) -> i16
  ret %10
}
)");

  // A 'continue' in a 'do' jumps to the condition block.
  CHECK(function_text(module, 4) == R"(define @d(%c: i16) -> i16 {
^bb0:
  %c.addr = alloc 2 {align = 2} : (i16) -> i16
  store %c, %c.addr : (i16, i16) -> ()
  jump ^bb1

^bb1:
  %0 = load %c.addr : (i16) -> i16
  %1 = cmp.sgt %0, 2 : (i16, i16) -> i16
  brif %1, ^bb2, ^bb3

^bb2:
  jump ^bb4

^bb3:
  %2 = load %c.addr : (i16) -> i16
  %3 = sub %2, 1 : (i16, i16) -> i16
  store %3, %c.addr : (i16, i16) -> ()
  jump ^bb4

^bb4:
  %4 = load %c.addr : (i16) -> i16
  brif %4, ^bb1, ^bb5

^bb5:
  %5 = load %c.addr : (i16) -> i16
  ret %5
}
)");

  // Each label names its block. The goto to done jumps forward, and the goto to top jumps back to form a loop.
  CHECK(function_text(module, 5) == R"(define @l(%n: i16) -> i16 {
^bb0:
  %n.addr = alloc 2 {align = 2} : (i16) -> i16
  %s = alloc 2 {align = 2} : (i16) -> i16
  store %n, %n.addr : (i16, i16) -> ()
  store 0, %s : (i16, i16) -> ()
  jump ^top

^top:
  %0 = load %n.addr : (i16) -> i16
  %1 = cmp.sle %0, 0 : (i16, i16) -> i16
  brif %1, ^bb1, ^bb2

^bb1:
  jump ^done

^bb2:
  %2 = load %n.addr : (i16) -> i16
  %3 = load %s : (i16) -> i16
  %4 = add %3, %2 : (i16, i16) -> i16
  store %4, %s : (i16, i16) -> ()
  %5 = load %n.addr : (i16) -> i16
  %6 = sub %5, 1 : (i16, i16) -> i16
  store %6, %n.addr : (i16, i16) -> ()
  jump ^top

^done:
  %7 = load %s : (i16) -> i16
  ret %7
}
)");

  // (void)x loads the volatile x and discards the value.
  CHECK(function_text(module, 6) == R"(define @keep() -> i16 {
^bb0:
  %x = alloc 2 {align = 2} : (i16) -> i16
  store 1, %x {volatile} : (i16, i16) -> ()
  %0 = load %x {volatile} : (i16) -> i16
  %1 = load %x {volatile} : (i16) -> i16
  ret %1
}
)");

  // In the increment and the return, the left operand of the comma stores a before the right operand loads b.
  CHECK(function_text(module, 7).contains(R"(^bb3:
  %1 = load %a.addr : (i16) -> i16
  %2 = add %1, 1 : (i16, i16) -> i16
  store %2, %a.addr : (i16, i16) -> ()
  %3 = load %b.addr : (i16) -> i16
  %4 = add %3, 1 : (i16, i16) -> i16
  store %4, %b.addr : (i16, i16) -> ()
  jump ^bb1

^bb4:
  %5 = load %a.addr : (i16) -> i16
  %6 = add %5, 1 : (i16, i16) -> i16
  store %6, %a.addr : (i16, i16) -> ()
  %7 = load %b.addr : (i16) -> i16
  ret %7
})"));
}

TEST_CASE("C lowering switch", "[scope:core][scope:core.langs][scope:core.langs.c][kind:int][arch:pep10]") {
  CompileContext ctx(pep10_data_layout());
  ssa::Module module;
  lower_source(ctx,
               "int dense(int x) { int r = 0; switch (x) { case 0: r = 1; case 1: r = 2; break; case 2: r = 3; break;\n"
               "  case 3: r = 4; break; default: r = 9; } return r; }\n"
               "int sparse(int x) { switch (x) { case -5: return 1; case 1: return 2; case 1000: return 3; }\n"
               "  return 0; }\n"
               "int folded(void) { switch (2) { case 1: return 1; case 2: return 5; default: return 7; }\n"
               "  return 0; }\n"
               "int skipped(int n) { int s = 0;\n"
               "  while (n) { n = n - 1; switch (n) { case 1: continue; default: s = s + 1; } }\n"
               "  return s; }\n"
               "int jumped(int n) { switch (n) { int x; case 1: x = 5; return x; default: return x; } }\n",
               module);
  REQUIRE(module.functions.size() == 5);
  for (const auto &fn : module.functions) CHECK(ssa::verify_ssa(*fn, module).empty());
  // Case 0 falls through into case 1, 'break' jumps to the epilog, and the switch lists the cases in source order.
  CHECK(function_text(module, 0) == R"(define @dense(%x: i16) -> i16 {
^bb0:
  %x.addr = alloc 2 {align = 2} : (i16) -> i16
  %r = alloc 2 {align = 2} : (i16) -> i16
  store %x, %x.addr : (i16, i16) -> ()
  store 0, %r : (i16, i16) -> ()
  %0 = load %x.addr : (i16) -> i16
  switch %0, ^sw.default, [0: ^sw.bb, 1: ^sw.bb.1, 2: ^sw.bb.2, 3: ^sw.bb.3]

^sw.bb:
  store 1, %r : (i16, i16) -> ()
  jump ^sw.bb.1

^sw.bb.1:
  store 2, %r : (i16, i16) -> ()
  jump ^sw.epilog

^sw.bb.2:
  store 3, %r : (i16, i16) -> ()
  jump ^sw.epilog

^sw.bb.3:
  store 4, %r : (i16, i16) -> ()
  jump ^sw.epilog

^sw.default:
  store 9, %r : (i16, i16) -> ()
  jump ^sw.epilog

^sw.epilog:
  %1 = load %r : (i16) -> i16
  ret %1
}
)");
  // Without a default, the switch jumps to the epilog when no case matches. A negative case value prints with its sign.
  CHECK(function_text(module, 1) == R"(define @sparse(%x: i16) -> i16 {
^bb0:
  %x.addr = alloc 2 {align = 2} : (i16) -> i16
  store %x, %x.addr : (i16, i16) -> ()
  %0 = load %x.addr : (i16) -> i16
  switch %0, ^sw.epilog, [-5: ^sw.bb, 1: ^sw.bb.1, 1000: ^sw.bb.2]

^sw.bb:
  ret 1

^sw.bb.1:
  ret 2

^sw.bb.2:
  ret 3

^sw.epilog:
  ret 0
}
)");
  // A constant selects its case, so the switch becomes a jump and lowering drops the other cases.
  CHECK(function_text(module, 2) == R"(define @folded() -> i16 {
^bb0:
  jump ^sw.bb

^sw.bb:
  ret 5
}
)");
  // 'continue' in a switch jumps to the header block of the enclosing loop.
  CHECK(function_text(module, 3).contains("^sw.bb:\n  jump ^bb1\n"));

  // x gets an alloc in the entry block although the switch jumps past its declaration.
  CHECK(function_text(module, 4).contains(R"(^bb0:
  %n.addr = alloc 2 {align = 2} : (i16) -> i16
  %x = alloc 2 {align = 2} : (i16) -> i16
  store %n, %n.addr : (i16, i16) -> ()
)"));
}

TEST_CASE("C lowering records source locations",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:int][arch:pep10]") {
  CompileContext ctx(pep10_data_layout());
  ssa::Module module;
  lower_to_ssa(ctx,
               parse_source(ctx, "#define TWICE(x) ((x) * 2)\n"
                                 "int f(int n) {\n"
                                 "  int y = n;\n"
                                 "  y = TWICE(y)\n"
                                 "      + 1;\n"
                                 "#line 40 \"renamed.c\"\n"
                                 "  return y;\n"
                                 "}\n"
                                 "void g(void) {\n"
                                 "}\n"),
               module);
  // The multiplication takes the location of TWICE, and #line sets the file and line of the last load.
  CHECK(ssa::to_string(*module.functions[0], module, ctx.sources()) == R"(define @f(%n: i16) -> i16 {
^bb0:
  %n.addr = alloc 2 {align = 2, loc = ["main.c", 2, 11]} : (i16) -> i16
  %y = alloc 2 {align = 2, loc = ["main.c", 3, 7]} : (i16) -> i16
  store %n, %n.addr {loc = ["main.c", 2, 11]} : (i16, i16) -> ()
  %0 = load %n.addr {loc = ["main.c", 3, 11]} : (i16) -> i16
  store %0, %y {loc = ["main.c", 3, 7]} : (i16, i16) -> ()
  %1 = load %y {loc = ["main.c", 4, 7]} : (i16) -> i16
  %2 = mul %1, 2 {loc = ["main.c", 4, 7]} : (i16, i16) -> i16
  %3 = add %2, 1 {loc = ["main.c", 5, 7]} : (i16, i16) -> i16
  store %3, %y {loc = ["main.c", 4, 5]} : (i16, i16) -> ()
  %4 = load %y {loc = ["renamed.c", 40, 10]} : (i16) -> i16
  ret %4 {loc = ["renamed.c", 40, 3]}
}
)");
  // The implicit return of g takes the location of its closing brace.
  CHECK(ssa::to_string(*module.functions[1], module, ctx.sources()).contains(R"(ret {loc = ["renamed.c", 43, 1]})"));
}

TEST_CASE("C lowering warns when control reaches the end of a non-void function",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:int][arch:pep10]") {
  constexpr std::string_view reached[] = {
      "int f(int x) { if (x) return 1; }",
      "int f(int x) { while (1) if (x) break; }",
      "int f(void) { if (0) return 1; }",
  };
  constexpr std::string_view not_reached[] = {
      "void f(void) {}",
      "int main(void) {}",
      "int f(int x) { if (x) return 1; else return 2; }",
      "int f(void) { while (1 == 1) {} }",
      "int f(void) { switch (1 + 1) { case 2: return 1; } }",
      "int f(void) { if (f) return 1; }",
      "_Noreturn void quit(void); int f(int x) { if (x) return 1; (*quit)(); }",
      "int f(void) { _Noreturn void quit(void); do quit(); while (0); }",
  };
  CompileContext ctx(pep10_data_layout());
  const auto lower = [&](std::string_view source) {
    ctx.reset();
    ssa::Module module;
    lower_to_ssa(ctx, parse_source(ctx, std::string(source)), module);
  };
  for (const auto source : reached) {
    INFO(source);
    lower(source);
    check_messages(ctx, std::string("control reaches end of non-void function"));
    // At the closing brace.
    CHECK(ctx.diagnostics().begin()->first.span.lower().column == source.size() - 1);
  }
  for (const auto source : not_reached) {
    INFO(source);
    lower(source);
    check_messages(ctx);
  }
}
