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

#include <string>
#include <string_view>
#include "lower.hpp"

using namespace c_lower_test;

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
    tac::Module module;
    lower_to_tac(ctx, parse_source(ctx, std::string(source)), module);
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
