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
#include <unordered_set>
#include <vector>
#include "core/compile/backend/pep10/frame_layout.hpp"
#include "core/ds/opaque_handle.hpp"
#include "core/langs/asmb/streamer.hpp"

namespace pepp::tc::backend::pep10 {

// Returns a new local label for each temporary with a frame offset, indexed by TmpID, and null for the others. Callers
// must pass a layout computed with every register 0, since assigning registers only removes temporaries from the frame.
std::vector<core::symbol::Entry *> create_slot_labels(const FrameLayout &frame, asmb::Context &ctx);

// Returns the valid assembler names held by temporaries of exactly one function and by no symbol of the module.
std::unordered_set<bts::StringID, bts::handle_hash<bts::StringID>> find_slot_names(const tac::Module &module);

// Labels a slot with one of the given names if all its temporaries, and no temporary in another slot, have that name.
// Callers must pass the final layout.
void replace_slot_labels(const tac::Function &fn, const tac::Module &module, const FrameLayout &frame,
                         const std::unordered_set<bts::StringID, bts::handle_hash<bts::StringID>> &slot_names,
                         std::span<core::symbol::Entry *> labels, asmb::Context &ctx);

// Sets each label to its temporary's frame offset and appends one .EQUATE line per label, commented with any
// name that differs from the label. Callers must pass offsets that fit in 2 bytes.
void append_slot_equates(const tac::Function &fn, const tac::Module &module, const FrameLayout &frame,
                         std::span<core::symbol::Entry *const> labels, asmb::StreamerBase &streamer);

} // namespace pepp::tc::backend::pep10
