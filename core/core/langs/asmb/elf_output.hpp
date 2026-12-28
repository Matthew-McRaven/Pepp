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
#include <map>
#include <optional>
#include <string>
#include <vector>
#include <zpp_bits.h>
#include "core/compile/ir_machine/attr_section.hpp"
#include "core/compile/ir_machine/line_base.hpp"
#include "core/compile/symbol/entry.hpp"
#include "core/compile/symbol/leaf_table.hpp"
#include "core/formats/dwarf/line_table.hpp"
#include "core/formats/elf/packed_elf.hpp"
#include "core/formats/elf/packed_io.hpp"
#include "core/formats/elf/packed_ops.hpp"
#include "core/integers.h"
#include "core/langs/asmb/object_code.hpp"
#include "core/math/bitmanip/leb128.hpp"
#include "core/math/bitmanip/span.hpp"
#include "fmt/format.h"

namespace pepp::bts {
class DebugInfoTree;
struct CommonInformationEntry;
}

namespace pepp::tc::asmb {
class Context;

// The producer of the assembly text.
enum class AssemblyOrigin : u8 { File, Preprocessor, Compiler };

// The inputs of debug info. File names are relative to the directory. A non-empty string replaces the default.
struct DebugLineFiles {
  std::optional<std::string> source, listing, directory;
  // Supplies the source files and lines of the program. If null, there is one source and no assembly unit.
  const Context *context = nullptr;
  // A compiler's entries for the source. Callers must also set context. If null, the assembler describes its symbols.
  const pepp::bts::DebugInfoTree *entries = nullptr;
  // The CIE shared by a compiler's functions. Callers must also set context. If null, the file gets no .debug_frame.
  const pepp::bts::CommonInformationEntry *cie = nullptr;
  // Selects the name and numbering of the assembly's compile unit. Preprocessed text has no file, so it gets no unit.
  AssemblyOrigin origin = AssemblyOrigin::File;
  // If true, a compiler writes .file and .loc directives into its assembly.
  bool loc_directives = false;
  // If false, write source lines only to ElfResult::source_lines.
  bool debug_info = true;
};

struct ElfResult {
  pepp::bts::AnyGrowableElf elf;
  // The source line table in section offsets, used to locate link errors.
  std::vector<pepp::bts::LineRange> source_lines;
};

// Returns an ET_REL with one section per entry of the program, each at address 0. If debug info is on, callers must
// then call write_debug_info().
ElfResult sections_to_elf(pepp::bts::ElfBits bits, pepp::bts::ElfEndian endian, pepp::bts::ElfMachineType machine,
                          const std::vector<std::pair<SectionDescriptor, std::vector<MachineIR *>>> &prog,
                          const ProgramObjectCodeResult &object_code, const pepp::core::symbol::LeafTable &symbols,
                          const DebugLineFiles &files);

// Lay the file out and return its bytes. Empty if there is no file.
std::vector<u8> elf_bytes(ElfResult &result);
// Write elf output to a stream without an intermediate vector in memory.
void write_elf(ElfResult &result, std::ostream &out);
// Lay the file out and hand back a read-only view of it, so a just-assembled program can be loaded without a trip
// through the file system. With a path, the image is also left on disk there.
pepp::bts::AnyInputElf to_input_elf(ElfResult &result, std::optional<std::string> path = std::nullopt);
} // namespace pepp::tc::asmb
