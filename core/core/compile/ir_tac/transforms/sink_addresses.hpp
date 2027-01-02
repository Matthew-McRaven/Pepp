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

#include "core/compile/ir_tac/function.hpp"

namespace pepp::tc::tac {

class PassContext;
struct Module;

// Computes the address of each stack array element again before every load and store, like address sinking in LLVM's
// CodeGenPrepare, so that a target can use its indexed addressing mode. Keeps an address used as a value, and
// one that is no cheaper to compute again.
void sink_addresses(Function &fn, const Module &module, PassContext &context);

} // namespace pepp::tc::tac
