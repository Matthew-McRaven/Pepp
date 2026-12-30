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

#include <string_view>
#include "core/compile/ir_tac/linkage.hpp"
#include "core/compile/ir_tac/module.hpp"
#include "core/compile/target/data_layout.hpp"
#include "core/langs/asmb/streamer.hpp"

namespace pepp::tc::backend {

// Returns a pointer-sized reference, plus a byte offset, to the symbol for a name in the module.
asmb::SymbolReference symbol_reference(asmb::Context &ctx, const DataLayout &layout, std::string_view name, i64 offset);

// Skips available_externally definitions. Call before instruction selection and data placement, since a body or
// initializer may use a later definition.
void define_symbols(asmb::Context &ctx, const tac::Module &module);

// Also exports the symbol unless the linkage is internal. Callers must pass a name defined by define_symbols().
void append_label(asmb::StreamerBase &streamer, const DataLayout &layout, std::string_view name, tac::Linkage linkage);

// Appends a .SIZE directive for the bytes since the function's label. Call right after the last line of the function.
void append_function_size(asmb::StreamerBase &streamer, const DataLayout &layout, std::string_view name);

// Appends a .SIZE directive, except for a local label (e.g., .L.str), which the assembler omits from .symtab.
void append_object_size(asmb::StreamerBase &streamer, const DataLayout &layout, std::string_view name, u64 size);

} // namespace pepp::tc::backend
