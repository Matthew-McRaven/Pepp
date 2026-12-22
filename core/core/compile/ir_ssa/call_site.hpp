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
#include "core/compile/ir_ssa/ref.hpp"
#include "core/compile/ir_ssa/signature.hpp"

namespace pepp::tc::ssa {

// One call's operands, stored on the Function because an Ins has room for only two.
struct CallSite {
  std::span<Ref> args;
  // The callee's signature at this call. Must have one parameter for each argument, variable arguments included.
  Signature signature;
};

} // namespace pepp::tc::ssa
