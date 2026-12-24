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

// Returns a new local label for each temporary with an offset in the frame and null for each other temporary, in a
// vector indexed by TmpID. Register allocation needs the labels before the final offsets are known. Callers must pass a
// layout computed with every register 0, since assigning registers only removes temporaries from the frame.
std::vector<core::symbol::Entry *> create_slot_labels(const FrameLayout &frame, AsmbContext &ctx);

// Sets the label of each temporary with an offset in the frame to that offset, and appends the label's .EQUATE line,
// with the temporary's name, if any, as the comment. Callers must pass a frame whose offsets fit in 2 bytes. Throws
// std::logic_error if an offset has no label.
void append_slot_equates(const ssa::Function &fn, const ssa::Module &module, const FrameLayout &frame,
                         std::span<core::symbol::Entry *const> labels, StreamerBase &streamer);

} // namespace pepp::tc::backend::pep10
