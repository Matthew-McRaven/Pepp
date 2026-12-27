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

#include <array>
#include <catch/catch.hpp>
#include <variant>
#include "./parser.hpp"
#include "core/langs/c/parse/parser_error.hpp"
#include "core/langs/c/types/builtin.hpp"

using namespace c_parser_test;

TEST_CASE("C parser reads function definitions with return statements",
          "[scope:core][scope:core.langs][kind:int][arch:*]") {
  CompileContext ctx(rv32_data_layout());
  const auto unit =
      parse_source(ctx, "char *x; long f(int, int x) { return x; } void g(void) { return; }\n"
                        "int h(int a[3]) { return sizeof(typeof(a)); } char *x; void l(void) { int x; }\n");
  REQUIRE_FALSE(ctx.has_errors());
  const auto value_of = [&](std::string_view name) {
    const auto &body = find_declaration(ctx, unit, name).body;
    REQUIRE(body);
    REQUIRE(body->statements.size() == 1);
    return std::get<ReturnStatement>(body->statements.front().node).value;
  };
  const auto &builtins = ctx.builtin_types();

  // 'x' in 'f' is the parameter, not the file-scope object, and 'return' converts its value to long.
  const auto f_value = value_of("f");
  REQUIRE(f_value);
  CHECK(f_value->type.type == TypeRef{builtins.get(IntKind::Long)});
  const auto &operand = unconverted(*f_value);
  CHECK(operand.type.type == TypeRef{builtins.get(IntKind::Int)});
  const auto &parameter = find_declaration(ctx, unit, "f").parameters[1];
  CHECK(std::get<IdentifierReference>(operand.node).name == parameter.name);
  CHECK(std::get<IdentifierReference>(operand.node).entity == parameter.entity);

  // The second global x shares the first x's entity. The parameter and the local x each get a new entity.
  const auto x_entity = find_declaration(ctx, unit, "x").entity;
  CHECK(x_entity);
  CHECK(unit.declarations[4].entity == x_entity);
  CHECK(parameter.entity != x_entity);
  const auto &body = find_declaration(ctx, unit, "l").body;
  REQUIRE(body);
  CHECK(std::get<DeclarationStatement>(body->statements[0].node).declarations[0].entity != x_entity);

  CHECK_FALSE(value_of("g"));

  // 'typeof' applied to an array parameter yields the adjusted pointer type (C23 6.7.2.5p4, footnote 157).
  const auto h_value = value_of("h");
  REQUIRE(h_value);
  const auto int_pointer = ctx.types().pointer_to({builtins.get(IntKind::Int), {}});
  CHECK(std::get<SizeQueryExpression>(unconverted(*h_value).node).operand_type.type == TypeRef{int_pointer});
}

TEST_CASE("C parser rejects invalid function definitions and resumes",
          "[scope:core][scope:core.langs][kind:int][arch:*]") {
  CompileContext ctx(rv32_data_layout());
  const auto unit = parse_source(ctx, "void v(void) { return 1; } int m(void) { return; }\n"
                                      "int *p(int q) { return 1; } int s(void) { goto 1; ) ; }\n"
                                      "int t(void) { { (y } return 0 } typedef int F(void) {} int k = sizeof q;\n"
                                      "int last(void) { return 0; } int e(void) { { return 0;");
  using enum ParseErrorCode;
  const std::array messages{
      to_string(ReturnHasExpression), to_string(ReturnMissingExpression), to_string(InvalidReturnValue),
      to_string(ExpectedName),        to_string(ExpectedExpression),      to_string(UnknownIdentifier, "y"),
      to_string(ExpectedSemicolon),   to_string(ExpectedSemicolon),       to_string(UnknownIdentifier, "q"),
      to_string(ExpectedRightBrace),
  };
  check_messages(ctx, messages);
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
          "[scope:core][scope:core.langs][kind:int][arch:*]") {
  CompileContext ctx(rv32_data_layout());
  // A prototype, unlike a definition, may name incomplete types.
  const auto unit = parse_source(ctx, "struct S; struct S d(struct S);\n"
                                      "void a(int i, struct S) {} struct S r(void) {}\n");
  using enum ParseErrorCode;
  check_messages(ctx, std::array{to_string(IncompleteParameter), to_string(IncompleteReturn)});
  REQUIRE(unit.declarations.size() == 3);
  for (const auto &declaration : unit.declarations) CHECK_FALSE(declaration.body);
}

TEST_CASE("C parser reads local declarations and nested blocks", "[scope:core][scope:core.langs][kind:int][arch:*]") {
  CompileContext ctx(rv32_data_layout());
  const auto unit = parse_source(ctx, "typedef char T, U;\n"
                                      "int f(int x) {\n"
                                      "  static_assert(sizeof(T) == 1);\n"
                                      "  int y = x, *p = &y; register int r = y;\n"
                                      "  { typedef long T; T z = *p; { int T = 1; return T; } }\n"
                                      "  return sizeof(T);\n"
                                      "  x = r; f(x); ;\n"
                                      "  if (x) if (r) ; else x = 0;\n"
                                      "  while (x) do { { break; } continue; } while (r);\n"
                                      "  for (int i = 0; i < x; i++) continue;\n"
                                      "  for (;;) break;\n"
                                      "  for (x = 0; x;) ;\n"
                                      "  switch ((T)x) {\n"
                                      "  case 1: if (x) case 4: break;\n"
                                      "  default: switch (sizeof x) { case -1: case 1: default: break; }\n"
                                      "  case 2: int w;\n"
                                      "  case 3: U: }\n"
                                      "  goto T; { inner: ; }\n"
                                      "  T: goto inner;\n"
                                      "}\n");
  REQUIRE_FALSE(ctx.has_errors());
  REQUIRE(unit.declarations.size() == 1);
  const auto &body = unit.declarations.front().body;
  REQUIRE(body);
  REQUIRE(body->statements.size() == 17);
  CHECK(declarations_in(body->statements[0]).empty());
  const auto locals = declarations_in(body->statements[1]);
  REQUIRE(locals.size() == 2);
  CHECK(ctx.idents().text(locals[0].name) == "y");
  // Block scope accepts a non-constant initializer.
  CHECK(locals[0].initializer);

  const auto &inner = std::get<CompoundStatement>(body->statements[3].node);
  REQUIRE(inner.statements.size() == 3);
  const auto z_declarations = declarations_in(inner.statements[1]);
  REQUIRE(z_declarations.size() == 1);
  const auto &builtins = ctx.builtin_types();
  CHECK(z_declarations[0].type.type == TypeRef{builtins.get(IntKind::Long)});

  // The outer typedef is visible again after the blocks.
  const auto &value = std::get<ReturnStatement>(body->statements[4].node).value;
  REQUIRE(value);
  CHECK(std::get<SizeQueryExpression>(unconverted(*value).node).operand_type.type ==
        TypeRef{builtins.get(BuiltinKind::Char)});

  const auto expression_of = [&](std::size_t index) {
    return std::get<ExpressionStatement>(body->statements[index].node).expression;
  };
  const auto assignment = expression_of(5);
  REQUIRE(assignment);
  CHECK(std::holds_alternative<AssignmentExpression>(assignment->node));
  const auto call = expression_of(6);
  REQUIRE(call);
  CHECK(std::holds_alternative<CallExpression>(call->node));
  CHECK_FALSE(expression_of(7));

  // Each 'else' binds to the nearest 'if' (C23 6.8.4.1p3).
  const auto &outer = std::get<IfStatement>(body->statements[8].node);
  CHECK(outer.condition.category == ValueCategory::RValue);
  CHECK_FALSE(outer.when_false);
  CHECK(std::get<IfStatement>(outer.when_true->node).when_false);

  // A loop body accepts 'continue', and 'break' in a nested block.
  const auto &loop = std::get<WhileStatement>(body->statements[9].node);
  CHECK(loop.condition.category == ValueCategory::RValue);
  const auto &do_body = std::get<CompoundStatement>(std::get<DoStatement>(loop.body->node).body->node);
  REQUIRE(do_body.statements.size() == 2);
  const auto &nested = std::get<CompoundStatement>(do_body.statements[0].node);
  REQUIRE(nested.statements.size() == 1);
  CHECK(std::holds_alternative<BreakStatement>(nested.statements.front().node));
  CHECK(std::holds_alternative<ContinueStatement>(do_body.statements[1].node));

  const auto for_at = [&](std::size_t index) { return std::get<ForStatement>(body->statements[index].node); };
  const auto counted = for_at(10);
  REQUIRE(counted.init);
  CHECK(std::get<DeclarationStatement>(counted.init->node).declarations.size() == 1);
  CHECK(counted.condition);
  CHECK(counted.increment);
  const auto endless = for_at(11);
  CHECK_FALSE(endless.init);
  CHECK_FALSE(endless.condition);
  CHECK_FALSE(endless.increment);
  const auto with_expression = for_at(12);
  REQUIRE(with_expression.init);
  CHECK(std::holds_alternative<ExpressionStatement>(with_expression.init->node));

  // The 'char' controlling expression and each case value take the promoted type.
  const auto &selection = std::get<SwitchStatement>(body->statements[13].node);
  const TypeRef int_type = builtins.get(IntKind::Int);
  CHECK(selection.condition.type.type == int_type);
  const auto &items = std::get<CompoundStatement>(selection.body->node).statements;
  REQUIRE(items.size() == 5);
  const auto &first = std::get<LabeledStatement>(items[0].node);
  CHECK(std::get<CaseLabel>(first.label).value == IntegerValue{1, int_type});
  // A label in a substatement belongs to the enclosing switch.
  const auto &branch = std::get<IfStatement>(first.substatement->node);
  const auto &branch_case = std::get<LabeledStatement>(branch.when_true->node);
  CHECK(std::holds_alternative<CaseLabel>(branch_case.label));
  CHECK(std::holds_alternative<BreakStatement>(branch_case.substatement->node));
  // The inner switch may repeat the outer 'case 1'. The 'case -1' label holds the next label as its substatement.
  const auto &default_statement = std::get<LabeledStatement>(items[1].node);
  CHECK(std::holds_alternative<DefaultLabel>(default_statement.label));
  const auto &nested_switch = std::get<SwitchStatement>(default_statement.substatement->node);
  const auto &nested_cases = std::get<CompoundStatement>(nested_switch.body->node).statements;
  REQUIRE(nested_cases.size() == 1);
  const auto &minus_one = std::get<LabeledStatement>(nested_cases.front().node);
  CHECK(std::get<CaseLabel>(minus_one.label).value.bits == 0xffff'ffff);
  CHECK(std::holds_alternative<CaseLabel>(std::get<LabeledStatement>(minus_one.substatement->node).label));
  // A label before a declaration or '}' has no statement.
  CHECK_FALSE(std::get<LabeledStatement>(items[2].node).substatement);
  CHECK(std::holds_alternative<DeclarationStatement>(items[3].node));
  const auto &last = std::get<LabeledStatement>(items[4].node);
  CHECK_FALSE(std::get<LabeledStatement>(last.substatement->node).substatement);

  // A typedef name may also be a label, since labels have their own name space (C23 6.2.3p1).
  const auto &labeled = std::get<LabeledStatement>(body->statements[16].node);
  const auto name = std::get<IdentID>(labeled.label);
  CHECK(ctx.idents().text(name) == "T");
  CHECK(std::get<GotoStatement>(body->statements[14].node).label == name);
  CHECK(std::holds_alternative<GotoStatement>(labeled.substatement->node));
}

TEST_CASE("C parser rejects invalid and unsupported block items", "[scope:core][scope:core.langs][kind:int][arch:*]") {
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
  using enum ParseErrorCode;
  const std::array messages{
      to_string(ReturnMissingExpression),     to_string(UnknownIdentifier, "U"),
      to_string(NotConstantInitializer),      to_string(BlockExternInitializer),
      to_string(StaticBlockFunction),         to_string(IncompatibleRedeclaration, "k"),
      to_string(IllegalFunctionStorage),      to_string(NonLocalVariableInFor),
      to_string(NonLocalVariableInFor),       to_string(NonVariableDeclarationInFor),
      to_string(NonVariableDeclarationInFor), to_string(NonVariableDeclarationInFor),
      to_string(ExpectedSemicolon),           to_string(Redefinition, "x"),
      to_string(AddressOfRegister),           to_string(AddressOfRegister),
      to_string(AddressOfRegister),           to_string(UnknownIdentifier, "A"),
  };
  check_messages(ctx, messages);
  REQUIRE(unit.declarations.size() == 10);
  CHECK(find_declaration(ctx, unit, "last").body);
  // The body of 'e' keeps the two declarations and the assignment.
  const auto &e_body = find_declaration(ctx, unit, "e").body;
  REQUIRE(e_body);
  CHECK(e_body->statements.size() == 3);
}

TEST_CASE("C parser rejects invalid branches, loops and jumps", "[scope:core][scope:core.langs][kind:int][arch:*]") {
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
  using enum ParseErrorCode;
  // The scope of 'A' ends with the 'if' statement, of 'B' with the first substatement, of 'T' at the '}', and of 'n'
  // with the 'for' statement.
  // Recovery skips each failed 'if' with its 'else', then resumes at 'x = C'.
  const std::array messages{
      to_string(ExpectedExpression),      to_string(StatementRequiresScalar), to_string(ExpectedExpression),
      to_string(UnknownIdentifier, "B"),  to_string(UnknownIdentifier, "A"),  to_string(UnknownIdentifier, "T"),
      to_string(StatementRequiresScalar), to_string(StatementRequiresScalar), to_string(UnknownIdentifier, "C"),
      to_string(ContinueNotInLoop),       to_string(BreakNotInLoopOrSwitch),  to_string(UnknownIdentifier, "n"),
      to_string(ExpectedWhile),           to_string(ExpectedSemicolon),
  };
  check_messages(ctx, messages);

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
  check_messages(labels,
                 std::array{to_string(StatementRequiresInteger), to_string(CaseNotInSwitch),
                            to_string(DefaultNotInSwitch), to_string(DuplicateCase), to_string(MultipleDefaultLabels),
                            to_string(NotConstant), to_string(ExpectedColon), to_string(ContinueNotInLoop),
                            to_string(LabelRedefinition, "L"), to_string(UndeclaredLabel, "M")});

  CompileOptions options;
  options.std = CStd::C89;
  CompileContext c89(rv32_data_layout(), options);
  parse_source(c89, "void g(void) { for (int i = 0;;) ; }\n");
  check_messages(c89, std::array{to_string(ForDeclarationRequiresC99)});

  options.std = CStd::C17;
  CompileContext c17(rv32_data_layout(), options);
  parse_source(c17, "void h(void) { switch (0) { case 0: int y; case 1: } }\n");
  check_messages(c17, std::array{to_string(LabelFollowedByDeclarationRequiresC23),
                                 to_string(LabelEndOfCompoundStatementRequiresC23)});
}
