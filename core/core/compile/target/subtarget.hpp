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

#include "core/arch/riscv/isa/rv_extensions.hpp"
#include "core/compile/target/data_layout.hpp"

namespace pepp::tc {

// The target of one compilation.
struct Subtarget {
  DataLayout layout;
  // The Pep targets ignore the extensions.
  riscv::Extensions extensions = riscv::Extensions::I;
};

} // namespace pepp::tc
