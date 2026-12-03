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
#include <expected>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include "core/architectures.hpp"
#include "core/compile/macro/macro_registry.hpp"
#include "core/driver/executable.hpp"
#include "core/langs/ldscript/ir.hpp"

namespace pepp {
class Book;
class Figure;
} // namespace pepp

namespace pepp::tc {
enum class OSKind { Full, BareMetal };
// Find the figure (including a linker script) representing the standard operating system, or nullopt if none.
std::shared_ptr<const Figure> find_standard_os(const Book &book, Architecture arch, OSKind kind);
// There are currently two copies of the OS. The "normal" one, which predates the linker, and the "new" one, which
// includes a linker script. This method converts from the normal/old one to the new one. Returns nullopt if no
// replacement exists for the given figure.
// TODO: remove when the old assembler has been deleted.
std::shared_ptr<const Figure> find_replacement_os(const Figure &os);
// Parse the "ld" fragment of os. Returns nullopt if os has none, or it does not parse.
std::optional<ldscript::Script> parse_os_script(const Figure &os);

// An OS ready for user programs to link against.
struct LinkedPep10OS {
  std::shared_ptr<ExecutableResult> executable;
  // Parent of each user program's registry.
  std::shared_ptr<const MacroRegistry> macros;
};

// Assemble os with an assembler listing and link it with its "ld" fragment. Its macros extend book's. Returns a null
// executable if os has no linker script, or the script does not parse. Otherwise check executable->ok().
LinkedPep10OS link_pep10_os(const Figure &os, const Book &book);
// Assemble source with an assembler listing and link it with script. Its macros extend book's.
LinkedPep10OS link_pep10_os(std::string name, std::string source, ldscript::Script script, const Book &book);
// Assemble a user program with assembler, hex and binary listings, and link it at address 0 against os, which supplies
// symbols and macros.
ExecutableResult link_pep10_user(std::string name, std::string source, const LinkedPep10OS &os);
// Format the loadable bytes of program as a .pepo file, starting from address 0. If terminated, "zz" follows the last
// byte. Must be ok(). Returns an error if a segment ends past the 16-bit address space.
std::expected<std::string, std::string> pep10_object_code(const ExecutableResult &program, bool terminated);
// Wrap the bytes of a .pepo file in a Pep/10 ET_REL whose only section is a read/write/execute .text.
bts::AnyInputElf pep10_object_elf(std::span<const u8> bytes);
} // namespace pepp::tc
