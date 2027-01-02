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
#pragma once

#include <unordered_set>
#include <utility>
#include "core/compile/backend/codegen_options.hpp"
#include "core/compile/backend/pep10/frame_layout.hpp"
#include "core/compile/ir_tac/function.hpp"
#include "core/compile/ir_tac/module.hpp"
#include "core/compile/regalloc/register_assignment.hpp"
#include "core/langs/asmb/streamer.hpp"
#include "core/langs/asmb_pep/ir_lines.hpp"

namespace pepp::tc::backend::pep10 {

// Allocates registers, then appends the function's label, code and slot equates. Returns the final frame layout and the
// assignment, whose cost counts code bytes weighted by LoopInfo::loop_weight(). Pass find_slot_names() to label slots
// with C names instead of local labels. Callers must pass a function in out-of-SSA form and a streamer on a
// define_symbols() context. Throws std::runtime_error as InstructionSelector does, and for a stack frame over 0xFFFF
// bytes.
std::pair<regalloc::RegisterAssignment, FrameLayout>
codegen_function(const tac::Function &fn, const tac::Module &module, asmb::Streamer<asmb_pep::Instruction> &streamer,
                 const CodeGenOptions &options = {},
                 const std::unordered_set<bts::StringID, bts::handle_hash<bts::StringID>> &slot_names = {});

} // namespace pepp::tc::backend::pep10
