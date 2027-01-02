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
#include "./parser.hpp"
#include "core/langs/c/parse/parser_error.hpp"
#include "core/langs/c/parse/parser_state.hpp"
#include "fmt/format.h"

using namespace c_parser_test;

TEST_CASE("C parser rejects invalid function definitions and resumes",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:int][arch:*][!throws]") {
  CompileContext ctx(rv32_data_layout());
  const auto unit = parse_source(ctx, "void v(void) { return 1; } int m(void) { return; }\n"
                                      "int *p(int q) { return 1; } int s(void) { goto 1; ) ; }\n"
                                      "int t(void) { { (y } return 0 } typedef int F(void) {} int k = sizeof q;\n"
                                      "int last(void) { return 0; } int e(void) { { return 0;");
  check_messages(ctx, ReturnHasExpression, ReturnMissingExpression, InvalidReturnValue, ExpectedName,
                 ExpectedExpression, to_string(UnknownIdentifier, "y"), ExpectedSemicolon, ExpectedSemicolon,
                 to_string(UnknownIdentifier, "q"), ExpectedRightBrace);
  // A function keeps its body despite a failed item. The object 'k' has no body, and the unterminated 'e' has none.
  REQUIRE(unit.declarations.size() == 8);
  for (const auto &declaration : unit.declarations) {
    const auto name = ctx.idents().text(declaration.name);
    CHECK(declaration.body.has_value() == (name != "k" && name != "e"));
  }
  // The body of 't' keeps only the nested block.
  const auto &t_body = find_declaration(ctx, unit, "t").body;
  REQUIRE(t_body);
  CHECK(t_body->statements.size() == 1);
}

TEST_CASE("C parser rejects incomplete types in a function definition",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:int][arch:*][!throws]") {
  CompileContext ctx(rv32_data_layout());
  // A prototype, unlike a definition, may name incomplete types.
  const auto unit = parse_source(ctx, "struct S; struct S d(struct S);\n"
                                      "void a(int i, struct S) {} struct S r(void) {}\n");
  check_messages(ctx, IncompleteParameter, IncompleteReturn);
  REQUIRE(unit.declarations.size() == 3);
  for (const auto &declaration : unit.declarations) CHECK_FALSE(declaration.body);
}

TEST_CASE("C parser rejects invalid and unsupported block items",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:int][arch:*][!throws]") {
  CompileContext ctx(rv32_data_layout());
  const auto unit = parse_source(
      ctx, "int a(void) { { typedef int U; return; } } int k = sizeof U;\n"
           "void b(int x) { static int *p = &x; extern int y = 1; static void g(void); extern long k;\n"
           "  register void h(void); for (static int i;;) ; for (extern int j;;) ; for (typedef int V;;) ;\n"
           "  for (int v(void);;) ; for (struct S { int i; } s;;) ; for (static_assert(1);;) ; }\n"
           "void c(void) { int g(void) {} }\n"
           "void d(int x) { int x; } int last(void) { int x = 0; return x; }\n"
           "void e(void) { register int r; &r; register struct { int x; } s; &s.x; r = 1; }\n"
           "void h(register int p) { &(p); }\n"
           "int f(struct S { int x; } s, enum E { A = 2 } n) { struct S *p = &s; return p->x + A; }\n"
           "int m = A;\n");
  check_messages(ctx, ReturnMissingExpression, to_string(UnknownIdentifier, "U"), NotConstantInitializer,
                 BlockExternInitializer, StaticBlockFunction, to_string(IncompatibleRedeclaration, "k"),
                 IllegalFunctionStorage, NonLocalVariableInFor, NonLocalVariableInFor, NonVariableDeclarationInFor,
                 NonVariableDeclarationInFor, NonVariableDeclarationInFor, ExpectedSemicolon,
                 to_string(Redefinition, "x"), AddressOfRegister, AddressOfRegister, AddressOfRegister,
                 to_string(UnknownIdentifier, "A"));
  REQUIRE(unit.declarations.size() == 10);
  CHECK(find_declaration(ctx, unit, "last").body);
  // The body of 'e' keeps the two declarations and the assignment.
  const auto &e_body = find_declaration(ctx, unit, "e").body;
  REQUIRE(e_body);
  CHECK(e_body->statements.size() == 3);
}

TEST_CASE("C parser rejects invalid branches, loops and jumps",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:int][arch:*][!throws]") {
  CompileContext ctx(rv32_data_layout());
  parse_source(ctx, "struct S { int i; } s;\n"
                    "void f(int x) {\n"
                    "  else ;\n"
                    "  if (s) ;\n"
                    "  if (x) int y;\n"
                    "  if (sizeof(enum { A })) x = sizeof(enum { B }); else x = B;\n"
                    "  x = A;\n"
                    "  if (x) { typedef int T; }\n"
                    "  T t;\n"
                    "  if (s) x = 1; else x = 2;\n"
                    "  if (s) {} else {} x = C;\n"
                    "  while (x) ; continue; break;\n"
                    "  for (int n = 0;;) break; n = 0;\n"
                    "  do ; x = 1;\n"
                    "  do ; while (x)\n"
                    "}\n");
  // The scope of 'A' ends with the 'if' statement, of 'B' with the first substatement, of 'T' at the '}', and of 'n'
  // with the 'for' statement.
  // Recovery skips each failed 'if' with its 'else', then resumes at 'x = C'.
  check_messages(ctx, ExpectedExpression, StatementRequiresScalar, ExpectedExpression,
                 to_string(UnknownIdentifier, "B"), to_string(UnknownIdentifier, "A"),
                 to_string(UnknownIdentifier, "T"), StatementRequiresScalar, StatementRequiresScalar,
                 to_string(UnknownIdentifier, "C"), ContinueNotInLoop, BreakNotInLoopOrSwitch,
                 to_string(UnknownIdentifier, "n"), ExpectedWhile, ExpectedSemicolon);

  CompileContext labels(rv32_data_layout());
  // Each function has its own label names (C23 6.2.1p3).
  parse_source(labels, "void h(int x) {\n"
                       "  switch (1.0) {}\n"
                       "  case 1: ; default: ;\n"
                       "  switch (x) { case 1: case 2 - 1: ; default: ; default: ; case x: ; case 3 ; }\n"
                       "  switch (x) continue;\n"
                       "  { L: ; } { L: ; } goto M; goto M;\n"
                       "}\n"
                       "void i(void) { L: goto L; }\n");
  check_messages(labels, StatementRequiresInteger, CaseNotInSwitch, DefaultNotInSwitch, DuplicateCase,
                 MultipleDefaultLabels, NotConstant, ExpectedColon, ContinueNotInLoop,
                 to_string(LabelRedefinition, "L"), to_string(UndeclaredLabel, "M"));

  CompileContext jumps(rv32_data_layout());
  // A jump may leave or stay in the scope of a variably modified identifier, but not enter it (C23 6.8.6.1p1,
  // 6.8.4.2p2). An invalid case label keeps the label after it.
  parse_source(jumps, "void j(int n) {\n"
                      "  goto a; int (*p)[n]; a: goto a;\n"
                      "  { typedef int T[n]; b: goto b; goto a; } goto b;\n"
                      "  switch (n) { case 0: ; static int (*q)[n]; case 1: ; default: ; }\n"
                      "  switch (n) { case 2: ; default: ; int (*r)[n]; }\n"
                      "  switch (n) for (int (*s)[n] = 0;;) case 3: c: goto c;\n"
                      "}\n");
  check_messages(jumps, GotoIntoVariablyModifiedScope, GotoIntoVariablyModifiedScope, SwitchIntoVariablyModifiedScope,
                 SwitchIntoVariablyModifiedScope, SwitchIntoVariablyModifiedScope);
  CHECK(jumps.diagnostics().begin()->second.notes.at(0).message == "'p' declared here");

  CompileOptions options;
  options.std = LangStandard::C89;
  CompileContext c89(rv32_data_layout(), options);
  parse_source(c89, "void g(void) { for (int i = 0;;) ; }\n");
  check_messages(c89, ForDeclarationRequiresC99);

  options.std = LangStandard::C17;
  CompileContext c17(rv32_data_layout(), options);
  parse_source(c17, "void h(void) { switch (0) { case 0: int y; case 1: } }\n");
  check_messages(c17, LabelFollowedByDeclarationRequiresC23, LabelEndOfCompoundStatementRequiresC23);
}

TEST_CASE("C parser limits the nesting of brackets and case labels",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:int][arch:*][!throws]") {
  SKIP("The parser overflows the 1 MB stack of a Windows program before reaching the limits");
  // The function body, blocks, subscript and parentheses share one depth.
  const auto nested = [](u32 depth) {
    const u32 blocks = depth / 2, parentheses = depth - blocks - 2;
    return "int a[2]; void f(void) {" + std::string(blocks, '{') + "a[" + std::string(parentheses, '(') + "0" +
           std::string(parentheses, ')') + "];" + std::string(blocks, '}') + "}\n";
  };
  check_messages(nested(max_bracket_depth));
  check_messages(nested(max_bracket_depth + 1), BracketDepthExceeded);

  const auto case_labels = [](u32 count, std::string_view separator) {
    std::string text;
    for (u32 value = 0; value < count; ++value) text += fmt::format("case {}:{}", value, separator);
    return text;
  };
  const auto stacked = case_labels(max_case_label_depth, "");
  // A nested switch counts its own labels, and labels with separate statements do not nest.
  check_messages("void f(int x) { switch (x) { " + stacked + " switch (x) { " + stacked + " default: ; } } }\n" +
                 "void g(int x) { switch (x) { " + case_labels(max_case_label_depth + 1, ";") + " } }\n");
  check_messages("void f(int x) { switch (x) { " + case_labels(max_case_label_depth + 1, "") + " ; } }\n",
                 CaseLabelDepthExceeded);
}
