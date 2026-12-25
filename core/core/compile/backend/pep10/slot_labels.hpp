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

#include <span>
#include <vector>
#include "core/compile/backend/pep10/frame_layout.hpp"
#include "core/langs/asmb/streamer.hpp"

namespace pepp::tc::backend::pep10 {

// Returns a new local label for each temporary with a frame offset, indexed by TmpID, and null for the others. Callers
// must pass a layout computed with every register 0, since assigning registers only removes temporaries from the frame.
std::vector<core::symbol::Entry *> create_slot_labels(const FrameLayout &frame, AsmbContext &ctx);

// Sets each temporary's label to its frame offset and appends its .EQUATE line, commented with the temporary's name, if
// any. Callers must pass offsets that fit in 2 bytes. Throws std::logic_error for an offset without a label.
void append_slot_equates(const ssa::Function &fn, const ssa::Module &module, const FrameLayout &frame,
                         std::span<core::symbol::Entry *const> labels, StreamerBase &streamer);

} // namespace pepp::tc::backend::pep10
