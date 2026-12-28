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

#include "core/driver/c_driver.hpp"
#include <catch/catch.hpp>
#include <string>
#include <utility>
#include <variant>
#include <vector>
#include "core/compile/ir_ssa/opcode.hpp"
#include "core/compile/ir_ssa/pass_pipeline.hpp"
#include "core/compile/observe/pass_log.hpp"
#include "core/compile/target/data_layout.hpp"
#include "core/formats/dwarf/line_table.hpp"
#include "core/formats/elf/packed_io.hpp"
#include "core/langs/c/context.hpp"
#include "core/langs/c/pp/preproc.hpp"

namespace {
using namespace pepp::tc;

DriverResult compile_string(std::string source, const c::CDriverOptions &options) {
  c::CompileContext ctx(pep10_data_layout());
  c::Preprocessor pp(ctx);
  return c::compile(ctx, pp, pp.open_string("main.c", std::move(source)), options);
}
} // namespace

TEST_CASE("C driver", "[scope:core][scope:core.driver][kind:int][arch:pep10]") {
  const std::string source = "int f(int x) { int y = x; return y; }\n";
  std::string il;
  c::CDriverOptions options{
      .level = ssa::OptimizationLevel::O1, .opt_bisect = {.intervals = pepp::core::IntervalSet<u32>{}}, .il = &il};

  auto unoptimized = compile_string(source, options);
  CHECK(unoptimized.elf() != nullptr);
  CHECK(il.contains(ssa::opcode_info(ssa::Opcode::Alloc).name));

  // No row covers line 3, and the whole return statement gets line 5.
  auto located = compile_string("int g(int);\nint f(int n) {\n  int sum;\n  sum = g(n);\n  return\n    sum;\n}\n",
                                {.debug_files = {.source = "main.c"}});
  REQUIRE(located.elf() != nullptr);
  const auto tables = std::visit([](const auto &file) { return pepp::bts::read_line_tables(*file); },
                                 pepp::bts::to_input_elf(located.elf()->elf));
  REQUIRE(tables.has_value());
  REQUIRE(tables->contains("main.c"));
  std::vector<u32> lines;
  for (const auto &row : tables->find("main.c")->second.ranges())
    if (lines.empty() || lines.back() != row.line) lines.push_back(row.line);
  CHECK(lines == std::vector<u32>{2, 4, 5});

  observe::PassLog log;
  options.opt_bisect.intervals->insert(1, 3);
  options.log = &log;
  auto partly_optimized = compile_string(source, options);
  CHECK(partly_optimized.elf() != nullptr);
  // Run 0 holds the input.
  CHECK(log.runs.size() == 1 + ssa::default_passes(options.level, pep10_data_layout(), options.opt_bisect).size());

  options.needs_object = false;
  options.log = nullptr;
  auto without_object = compile_string(source, options);
  CHECK(without_object.ok());
  CHECK(without_object.elf() == nullptr);
}

TEST_CASE("C driver errors", "[scope:core][scope:core.driver][kind:int][arch:pep10][!throws]") {
  auto rejected = compile_string("int f(void) { return x; }\n", {});
  CHECK_FALSE(rejected.ok());
  CHECK(rejected.unchecked_elf() == nullptr);
  REQUIRE(rejected.diagnostics.count() > 0);
  // compile() copies the source table, so the file ID resolves after the CompileContext dies.
  CHECK(rejected.context->sources().name(rejected.diagnostics.begin()->first.file) == "main.c");
}
