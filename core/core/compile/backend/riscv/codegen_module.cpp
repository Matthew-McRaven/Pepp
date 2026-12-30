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
#include "core/compile/backend/riscv/codegen_module.hpp"
#include <optional>
#include <vector>
#include "core/compile/backend/codegen_module.hpp"
#include "core/compile/backend/riscv/asm_printer.hpp"
#include "core/compile/backend/riscv/call_lowering.hpp"
#include "core/compile/backend/riscv/expand_integers.hpp"
#include "core/compile/backend/riscv/frame_lowering.hpp"
#include "core/compile/backend/riscv/instruction_selection.hpp"
#include "core/compile/backend/riscv/register_allocation.hpp"
#include "core/compile/backend/symbols.hpp"
#include "core/compile/ir_machine/line_function.hpp"
#include "core/langs/asmb_riscv/pseudo_instructions.hpp"

namespace pepp::tc::backend::riscv {

namespace {
void codegen_function(tac::Function &fn, tac::Module &module, asmb::Streamer<asmb_riscv::Instruction> &streamer) {
  const std::size_t source_tmp_count = fn.tmps.size();
  lower_calls(fn, module);
  expand_integers(fn);
  select_instructions(fn);
  allocate_registers(fn);
  lower_frame(fn);
  const auto first = streamer.context().lines().size();
  const std::vector<JumpTable> jump_tables = append_function(fn, module, streamer);
  // TODO: once we write .debug_frame, record the offset of each DW_AT_location (DWARF 5 Section 4.1 item 4).
  const std::vector<std::optional<i32>> object_offsets(source_tmp_count);
  auto *function = streamer.context().make_function(first);
  function->object_offsets = streamer.context().arena().copy_array<std::optional<i32>>(object_offsets);
  append_function_size(streamer, module.subtarget.layout, module.names.text(fn.name));
  append_jump_tables(streamer, jump_tables);
}
} // namespace

void codegen_module(DiagnosticTable &diagnostics, tac::Module &module,
                    asmb::Streamer<asmb_riscv::Instruction> &streamer) {
  define_symbols(streamer.context(), module);
  asmb_riscv::insert_pseudo_instructions(*streamer.context().macros());
  streamer.append_section(".text", SectionFlags({.r = true, .x = true}));
  append_module(diagnostics, module, streamer, [&](tac::Function &fn) { codegen_function(fn, module, streamer); });
}

} // namespace pepp::tc::backend::riscv
