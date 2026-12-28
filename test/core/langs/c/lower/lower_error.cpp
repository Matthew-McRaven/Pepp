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

#include "core/langs/c/lower/lower_error.hpp"
#include <string>
#include <string_view>
#include <utility>
#include "fmt/format.h"
#include "lower.hpp"

using namespace c_lower_test;

TEST_CASE("C lowering reports unimplemented constructs",
          "[scope:core][scope:core.langs][scope:core.langs.c][kind:int][arch:*][!throws]") {
  using enum LowerErrorCode;
  constexpr std::pair<LowerErrorCode, std::string_view> sources[] = {
      {NoPrototype, "int g(); void f(void) { g(1); }"},
      {FunctionTypeWithoutValueClass, "void f(double x) {}"},
      {Condition, "void f(void) { if (1.0) {} }"},
      {SwitchCondition, "void f(void) { switch ((_BitInt(9))1) {} }"},
      {Expression, "void f(void) { 1.0; }"},
      {ObjectWithoutValueClass, "void f(void) { double x; }"},
      {ObjectWithoutDataType, "_BitInt(40) x = 1;"},
      {AggregateCopySize, "struct s { char a[1 << 24]; }; void f(struct s *p) { *p = *p; }"},
      {VolatileAggregate, "struct s { int a; }; volatile struct s v; void f(struct s x) { v = x; }"},
      {VolatileRecord, "struct s { int a; }; volatile struct s v; void f(void) { struct s x = v; }"},
      {VolatileAggregateInitializer, "void f(int n) { volatile struct { int a; } x = {n}; }"},
      {FloatingInitializer, "double x = 1;"},
      {NotConstantInitializer, "void f(void) { int x[1] = {1 / 0}; }"},
      {InitializerWithoutValueClass, "void f(int n) { struct { double a; } x = {n}; }"},
      {RecordInitializedByExpression, "struct s { int a; }; constexpr struct s c = {1}; struct s x = c;"},
      {EmbedInWideArray, "int x[] = {\n#embed \"/r.bin\"\n};"},
      {UndeclaredEntity, "void f(void) { extern int x; static int *p = &x; }"},
      {BitFieldWithoutAccess, "struct s { long long a : 40; }; int f(struct s *p) { return p->a; }"},
  };
  for (const auto &[code, source] : sources) {
    INFO(source);
    // Only RV32 can hold a 2^24-byte record, and only Pep/10 gives _BitInt(40) a size with no data type.
    CompileContext ctx(code == AggregateCopySize ? rv32_data_layout() : pep10_data_layout());
    // Only before C23 does () declare a function without a prototype.
    if (code == NoPrototype) ctx.options().std = LangStandard::C17;
    ctx.vfs().add_file("/r.bin", "a");
    tac::Module module;
    lower_to_tac(ctx, parse_source(ctx, std::string(source)), module);
    check_messages(ctx, fmt::format("sorry, unimplemented: lowering {}", to_string(code)));
    CHECK(module.functions.empty());
  }
}
