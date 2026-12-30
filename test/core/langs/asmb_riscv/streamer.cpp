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
#include "core/langs/asmb/streamer.hpp"
#include <catch/catch.hpp>
#include <memory>
#include <string>
#include <vector>
#include "core/compile/symbol/leaf_table.hpp"
#include "core/driver/asmb_driver.hpp"
#include "core/langs/asmb_riscv/expression_options.hpp"
#include "core/langs/asmb_riscv/ir_lines.hpp"

TEST_CASE("RISCV ASM lines from a streamer", "[scope:core][scope:core.langs][kind:int][arch:rv]") {
  using namespace pepp::tc;
  using enum RvOp;
  auto context = std::make_unique<asmb::Context>();
  asmb::Streamer<asmb_riscv::Instruction> streamer{*context};
  const auto f = context->symbol_table()->reference("f"), x = context->symbol_table()->reference("x");
  const auto modified = [&](std::string_view modifier, const auto &symbol, i64 offset) {
    return asmb_riscv::modified_symbol(*context, modifier, *symbol, offset);
  };
  streamer.append_section(".text", SectionFlags({.r = true, .x = true}));
  streamer.append_instruction({.op = AUIPC, .rd = 1, .imm = modified("%call_plt", f, 0)});
  streamer.append_instruction({.op = JALR, .rd = 1, .rs1 = 1, .imm = asmb::Immediate{.value = 0, .size = 4}});
  streamer.append_instruction({.op = LUI, .rd = 31, .imm = modified("%hi", x, -4)});
  streamer.append_instruction({.op = SW, .rs1 = 31, .rs2 = 10, .imm = modified("%lo", x, -4)});
  streamer.append_instruction({.op = JAL, .imm = asmb::SymbolReference{.target = {.symbol = f.get()}, .size = 4}});

  auto result = assemble_riscv({}, riscv::Extensions::I, {.source = true}, std::move(context));
  CHECK(result.ok());
  REQUIRE(result.formatted_source);
  const std::vector<std::string> instructions(result.formatted_source->begin() + 1, result.formatted_source->end());
  CHECK(instructions == std::vector<std::string>{
                            "         auipc   x1, %call_plt(f)",
                            "         jalr    x1, 0(x1)",
                            "         lui     x31, %hi(x - 4)",
                            "         sw      x10, %lo(x - 4)(x31)",
                            "         jal     x0, f",
                        });
}
