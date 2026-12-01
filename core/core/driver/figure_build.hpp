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
#include <memory>
#include <string>
#include "core/compile/macro/macro_registry.hpp"
#include "core/driver/executable.hpp"

namespace pepp {
class Book;
class Figure;
} // namespace pepp

namespace pepp::tc {
// An OS ready for user programs to link against.
struct LinkedPep10OS {
  std::shared_ptr<ExecutableResult> executable;
  // Parent of each user program's registry.
  std::shared_ptr<const MacroRegistry> macros;
};

// Assemble os and link it with its "ld" fragment. Its macros extend book's. Returns a null executable if os has no
// linker script, or the script does not parse. Otherwise check executable->ok().
LinkedPep10OS link_pep10_os(const Figure &os, const Book &book);
// Assemble a user program with assembler, hex and binary listings, and link it at address 0 against os, which supplies
// symbols and macros.
ExecutableResult link_pep10_user(std::string name, std::string source, const LinkedPep10OS &os);
} // namespace pepp::tc
