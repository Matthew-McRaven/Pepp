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
#include <vector>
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
// Parse the linker script in fragment of os (e.g., "ld", "relink"). Returns nullopt if os has none, or it does not parse.
std::optional<ldscript::Script> parse_os_script(const Figure &os, const std::string &fragment = "ld");

// A Pep/9 or Pep/10 OS ready for user programs to link against.
struct LinkedOS {
  Architecture arch = Architecture::NO_ARCH;
  std::shared_ptr<ExecutableResult> executable;
  // Parent of each user program's registry. Null for Pep/9, which has no macros.
  std::shared_ptr<const MacroRegistry> macros;
};

// Assemble os with an assembler listing and link it with its "ld" fragment. For Pep/10, its macros extend book's.
// Returns a null executable if os has no linker script, or the script does not parse. Otherwise check executable->ok().
LinkedOS link_pep_os(const Figure &os, const Book &book);
// Assemble source for arch with an assembler listing and link it with script. For Pep/10, its macros extend book's.
LinkedOS link_pep_os(Architecture arch, std::string name, std::string source, ldscript::Script script,
                     const Book &book);
// The outputs requested for a user program by default.
inline const FormattingConfig user_formatting{.listings = {ListingKind::Assembler, ListingKind::Hex, ListingKind::Binary}};
// Assemble a user program, linking it against an os that supplies symbols and macros. The user program is placed at
// address 0. Specified listings are produced.
ExecutableResult link_pep_user(std::string name, std::string source, const LinkedOS &os,
                               const FormattingConfig &formatting = user_formatting);
// Returns the loadable bytes of program, starting from address 0. Must be ok(). Returns an error if a segment ends past
// the 16-bit address space.
std::expected<std::vector<u8>, std::string> pep_object_bytes(const ExecutableResult &program);
// Format the loadable bytes of program as a .pepo file. If terminated, "zz" follows the last byte. Must be ok().
std::expected<std::string, std::string> pep_object_code(const ExecutableResult &program, bool terminated);
// Wrap the bytes of a .pepo file in an ET_REL for arch whose only section is a read/write/execute .text.
bts::AnyInputElf pep_object_elf(Architecture arch, std::span<const u8> bytes);
} // namespace pepp::tc
