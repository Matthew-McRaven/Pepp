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

#include "core/langs/c/lower/record_type.hpp"
#include <catch/catch.hpp>
#include <string>
#include "core/compile/ir_tac/verifier.hpp"
#include "fmt/format.h"
#include "lower.hpp"

using namespace c_lower_test;

TEST_CASE("C lowering reaches a member at its offset in the record",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:int][arch:*]") {
  for (const auto &layout : {pep10_data_layout(), rv32_data_layout()}) {
    CompileContext ctx(layout);
    tac::Module module;
    lower_source(ctx,
                 "struct S { char c; int i; }; union U { int i; char c; };\n"
                 "int get(struct S *p) { return p->i; }\n"
                 "void set(void) { struct S s; s.i = 3; }\n"
                 "int first(union U *u) { return u->c; }\n"
                 "void copy(struct S *p) { struct S a; a = *p; struct S c = a, d; d = (a.i, c);\n"
                 "  int t[2]; t; d; (void)c; (void)set(); }\n"
                 "int measure(struct S *p) { return sizeof p->i + alignof(struct S); }\n",
                 module);
    REQUIRE(module.functions.size() == 5);
    for (const auto &fn : module.functions) CHECK(tac::verify_ssa(*fn, module).empty());
    // The char pads to the alignment of int, so i sits one int from the start.
    const u64 int_size = layout.int_spec(IntKind::Int).size;
    const u64 int_bits = 8 * int_size;
    CHECK(function_text(module, 0).contains(fmt::format("add %0, {} :", int_size)));
    // The slot spans the whole record, since the char is padded to the alignment of int.
    CHECK(function_text(module, 1) == fmt::format(R"(define @set() {{
^bb0:
  %s = alloc {1} {{align = {0}}} : (i{2}) -> i{2}
  %0 = add %s, {0} : (i{2}, i{2}) -> i{2}
  store 3, %0 : (i{2}, i{2}) -> ()
  ret
}}
)",
                                                  int_size, 2 * int_size, int_bits));
    // A union member is at offset zero, so the access adds nothing.
    CHECK_FALSE(function_text(module, 2).contains(" = add "));
    // The first assignment copies the record loaded through the parameter into a. The initializer copies a into c, and
    // the second assignment copies c, the right operand of a comma, into d.
    // The last statements of copy discard an array, two records and a void call. Each only has to lower and verify.
    const std::string copy = function_text(module, 3);
    const auto blit = [&](std::string_view source, std::string_view destination) {
      return fmt::format("blit {0}, %{1} {{size = {2}, align = {4}}} : (i{3}, i{3}) -> ()", source, destination,
                         2 * int_size, int_bits, layout.int_spec(IntKind::Int).align);
    };
    CHECK(copy.contains(blit("%0", "a")));
    CHECK(copy.contains(blit("%a", "c")));
    CHECK(copy.contains(blit("%c", "d")));
    // sizeof does not evaluate p->i, so no load appears.
    const std::string measure = function_text(module, 4);
    CHECK(measure.contains(fmt::format("add {0}, {0} :", int_size)));
    CHECK_FALSE(measure.contains("load"));
  }
}

TEST_CASE("C lowering defines an IL type for each record",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:int][arch:*]") {
  for (const auto &layout : {pep10_data_layout(), rv32_data_layout()}) {
    CompileContext ctx(layout);
    const TranslationUnit unit = parse_source(ctx, "struct In { char c; short s; };\n"
                                                   "struct S { char c; int i; struct In n; int a[2]; } s;\n"
                                                   "union U { char c; int i; long l; char b[7]; } u;\n");
    tac::Module module;
    module.subtarget = ctx.subtarget();
    ModuleState state(ctx, module);
    for (const std::string_view name : {"s", "u"}) {
      const Declaration &declaration = find_declaration(ctx, unit, name);
      const RecordType &record = cast_as<RecordType>(declaration.type.type);
      const auto type = get_or_create_record_type(state, record, declaration.name_site);
      CHECK(get_or_create_record_type(state, record, declaration.name_site) == type);
      CHECK(module_text(module).contains(fmt::format(
          "!{}.{} = {{ [{} x i8] }} {{align = {}}}\n", record.kind() == StructOrUnion::Struct ? "struct" : "union",
          ctx.idents().text(record.tag()), record.layout().size, record.layout().align)));
    }
    // Index 0 is unused. In, the type of S.n, adds no type.
    CHECK(module.types.size() == 3);
  }
}

TEST_CASE("C lowering returns a record as the address of its bytes",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:int][arch:*]") {
  for (const auto &layout : {pep10_data_layout(), rv32_data_layout()}) {
    CompileContext ctx(layout);
    tac::Module module;
    lower_source(ctx,
                 "struct P { int x; int y; };\n"
                 "struct P make(int a) { struct P p; p.x = a; p.y = 2; return p; }\n"
                 "int use(void) { struct P q = make(1); return _Generic(q, struct P: make(3).y) + q.x; }\n",
                 module);
    REQUIRE(module.functions.size() == 2);
    for (const auto &fn : module.functions) CHECK(tac::verify_ssa(*fn, module).empty());
    const u64 int_size = layout.int_spec(IntKind::Int).size;
    const u64 int_bits = 8 * int_size;
    const std::string make = function_text(module, 0);
    CHECK(make.contains(fmt::format("define @make(%a: i{}) -> !struct.P {{", int_bits)));
    CHECK(make.contains("ret %p\n"));
    // The first call initializes q by copying the returned record. The second yields the address of y from inside a
    // generic selection, which lower_expression looks through.
    const std::string use = function_text(module, 1);
    CHECK(use.contains("blit %0, %q"));
    CHECK(use.contains(fmt::format("add %1, {} :", int_size)));
  }
}

TEST_CASE("C lowering passes a record parameter as the address of its bytes",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:int][arch:*]") {
  for (const auto &layout : {pep10_data_layout(), rv32_data_layout()}) {
    CompileContext ctx(layout);
    tac::Module module;
    lower_source(ctx,
                 "struct P { int x; int y; };\n"
                 "int sum(struct P p) { return p.x + p.y; }\n"
                 "struct P make(int a);\n"
                 "int call_sum(void) { struct P q = make(4); return sum(q); }\n",
                 module);
    REQUIRE(module.functions.size() == 2);
    for (const auto &fn : module.functions) CHECK(tac::verify_ssa(*fn, module).empty());
    // The parameter is the record's address, so the callee allocs no slot, and the call passes %q.
    const std::string sum = function_text(module, 0);
    CHECK(sum.contains(fmt::format("define @sum(%p: i{} {{byval = !struct.P}}) -> i{}", tac::pointer_type(layout).bits,
                                   8 * layout.int_spec(IntKind::Int).size)));
    CHECK_FALSE(sum.contains("alloc"));
    const std::string call_sum = function_text(module, 1);
    const auto start = call_sum.find("call @sum");
    REQUIRE(start != std::string::npos);
    const std::string call = call_sum.substr(start, call_sum.find('\n', start) - start);
    CHECK(call.contains("%q"));
  }
}
