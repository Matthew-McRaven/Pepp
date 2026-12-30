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

#include "core/compile/backend/pep10/codegen_module.hpp"
#include <optional>
#include <vector>
#include "core/compile/backend/codegen_module.hpp"
#include "core/compile/backend/pep10/calling_convention.hpp"
#include "core/compile/backend/pep10/codegen_function.hpp"
#include "core/compile/backend/pep10/frame_layout.hpp"
#include "core/compile/backend/pep10/peephole.hpp"
#include "core/compile/backend/pep10/redundant_loads.hpp"
#include "core/compile/backend/pep10/slot_labels.hpp"
#include "core/compile/backend/symbols.hpp"

namespace pepp::tc::backend::pep10 {

namespace {
// Returns the layout's offsets from the canonical frame address.
std::vector<std::optional<i32>> object_offsets(const FrameLayout &frame) {
  const auto from_cfa = [&](u32 offset) { return static_cast<i32>(offset - frame.size - return_address_bytes); };
  std::vector<std::optional<i32>> ret;
  for (const std::optional<u32> offset : frame.offsets) ret.push_back(offset.transform(from_cfa));
  return ret;
}
} // namespace

void codegen_module(DiagnosticTable &diagnostics, const tac::Module &module,
                    asmb::Streamer<asmb_pep::Instruction> &streamer, const CodeGenOptions &options) {
  using namespace bits;
  using enum CodeGenOptimizations;
  define_symbols(streamer.context(), module);
  const auto slot_names = find_slot_names(module);
  append_module(diagnostics, module, streamer, [&](const tac::Function &fn) {
    const auto first = streamer.context().lines().size();
    const FrameLayout frame = codegen_function(fn, module, streamer, options, slot_names).second;
    auto *function = streamer.context().make_function(first);
    function->object_offsets = streamer.context().arena().copy_array<std::optional<i32>>(object_offsets(frame));
    if (any(options.optimizations & RemoveRedundantLoads)) remove_redundant_loads(*function, streamer.context());
    if (any(options.optimizations & Peephole)) run_peephole(*function, streamer.context());
    append_function_size(streamer, module.subtarget.layout, module.names.text(fn.name));
  });
}

} // namespace pepp::tc::backend::pep10
