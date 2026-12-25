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

#include "core/compile/backend/pep10/slot_labels.hpp"
#include <memory>
#include "core/compile/ir_machine/attr_comment.hpp"
#include "core/compile/symbol/entry.hpp"
#include "core/compile/symbol/value.hpp"

namespace pepp::tc::backend::pep10 {

std::vector<core::symbol::Entry *> create_slot_labels(const FrameLayout &frame, AsmbContext &ctx) {
  std::vector<core::symbol::Entry *> ret(frame.offsets.size());
  for (std::size_t tmp = 0; tmp < ret.size(); ++tmp)
    if (frame.offsets[tmp]) ret[tmp] = ctx.local_symbol();
  return ret;
}

void append_slot_equates(const ssa::Function &fn, const ssa::Module &module, const FrameLayout &frame,
                         std::span<core::symbol::Entry *const> labels, StreamerBase &streamer) {
  bts::ObjectArena &arena = streamer.context().arena();
  for (std::size_t tmp = 0; tmp < frame.offsets.size(); ++tmp)
    if (const std::optional<u32> offset = frame.offsets[tmp]) {
      core::symbol::Entry *label = tmp < labels.size() ? labels[tmp] : nullptr;
      // Append the line before setting the value, since append_equate() throws on a null label.
      DotEquate *line = streamer.append_equate(label, Immediate{.value = *offset, .size = 2});
      label->value = std::make_shared<core::symbol::ConstantValue>(*offset, 2);
      const std::string_view name = module.names.text(fn.tmps[tmp].name);
      // The context may outlive the Module, which owns the name.
      if (!name.empty()) line->insert<Comment>(arena, arena.copy_text(name));
    }
}

} // namespace pepp::tc::backend::pep10
