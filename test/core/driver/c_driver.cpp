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
#include "core/compile/ir_ssa/opcode.hpp"
#include "core/compile/ir_ssa/pass_pipeline.hpp"
#include "core/compile/observe/pass_log.hpp"
#include "core/compile/target/data_layout.hpp"
#include "core/langs/c/context.hpp"
#include "core/langs/c/pp/preproc.hpp"

TEST_CASE("C driver", "[scope:core][scope:core.driver][kind:int][arch:pep10]") {
  using namespace pepp::tc;

  const auto compile_string = [](std::string source, const c::CDriverOptions &options) {
    c::CompileContext ctx(pep10_data_layout());
    c::Preprocessor pp(ctx);
    return c::compile(ctx, pp, pp.open_string("main.c", std::move(source)), options);
  };
  const std::string source = "int f(int x) { int y = x; return y; }\n";
  std::string il;
  c::CDriverOptions options{
      .level = ssa::OptimizationLevel::O1, .opt_bisect = {.intervals = pepp::core::IntervalSet<u32>{}}, .il = &il};

  auto unoptimized = compile_string(source, options);
  CHECK(unoptimized.elf() != nullptr);
  CHECK(il.contains(ssa::opcode_info(ssa::Opcode::Alloc).name));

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

  auto rejected = compile_string("int f(void) { return x; }\n", {});
  CHECK_FALSE(rejected.ok());
  CHECK(rejected.unchecked_elf() == nullptr);
  REQUIRE(rejected.diagnostics.count() > 0);
  // compile() copies the source table, so the file ID resolves after the CompileContext dies.
  CHECK(rejected.context->sources().name(rejected.diagnostics.begin()->first.file) == "main.c");
}
