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
#include <map>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <variant>
#include <vector>
#include "core/arch/riscv/isa/rv_extensions.hpp"
#include "core/architectures.hpp"
#include "core/compile/diagnostic/diagnostic_table.hpp"
#include "core/compile/macro/macro_table.hpp"
#include "core/langs/asmb/context.hpp"
#include "core/langs/asmb/object/elf_output.hpp"
#include "core/langs/asmb/object/listing.hpp"

namespace pepp::tc {

struct ListingOptions {
  bool omit_false_conditionals = false;
  bool omit_debugging_directives = false;
  bool include_macro_expansions = false;
  bool list_macro_definitions = false;
};
// The produce outputs besides the ELF.
struct FormattingOptions {
  ListingOptions listing_options;
  // Format the IR as source code, unless parsing fails fatally.
  bool source = false;
  // Listings to produce, if assembly succeeds.
  std::set<asmb::ListingKind> listings;
};
FormattingOptions default_formatting(Architecture arch);

// Assembler options for one architecture.
struct RISCVDriverOptions {
  std::vector<std::pair<std::string, u32>> symdefs;
  std::shared_ptr<pepp::tc::MacroTable> macros = nullptr;
  asmb::DebugLineFiles debug_files;
  riscv::Extensions extensions = riscv::Extensions::I;
};
struct Pep10DriverOptions {
  std::vector<std::pair<std::string, u32>> symdefs;
  std::shared_ptr<pepp::tc::MacroTable> macros = nullptr;
  asmb::DebugLineFiles debug_files;
};
// Pep/9 does not support macros.
struct Pep9DriverOptions {
  std::vector<std::pair<std::string, u32>> symdefs;
  asmb::DebugLineFiles debug_files;
};
using DriverOptions = std::variant<RISCVDriverOptions, Pep10DriverOptions, Pep9DriverOptions>;

class DriverResult {
public:
  DiagnosticTable diagnostics;
  // The symbols and file names of the assembly. Held by pointer because a context cannot move.
  std::unique_ptr<asmb::Context> context = std::make_unique<asmb::Context>();
  bool ok() const { return diagnostics.count(Severity::Error) == 0; }
  // An ELF file suitable for linking+loading that is null unless ok().
  asmb::ElfResult *elf() { return ok() ? unchecked_elf() : nullptr; }
  // An ELF file generated despite errors, for debugging purposes and generating listings.
  // Always null after a fatal error, but may be non-null after non-fatal errors.
  asmb::ElfResult *unchecked_elf() { return _elf ? &*_elf : nullptr; }
  void set_elf(asmb::ElfResult elf) { _elf = std::move(elf); }

  // If parsing succeeded, the formatted source code of the input program. Else nullopt.
  std::optional<std::vector<std::string>> formatted_source;
  // An entry per requested listing once an ELF was written, even if there were non-fatal errors. RISC-V supplies only
  // ListingKind::Assembler.
  std::map<asmb::ListingKind, asmb::Listing> listings;
  // Format a requested listing with the addresses and object code of the ELF file.
  std::expected<std::vector<std::string>, std::string> listing(asmb::ListingKind kind = asmb::ListingKind::Assembler);

private:
  std::optional<asmb::ElfResult> _elf;
};

// Dispatch to the assembler based on the target architecture.
DriverResult assemble(const DriverOptions &options, const FormattingOptions &, std::string source);

// Per-architecture entry points, for callers that already know the target.
DriverResult assemble_riscv(const RISCVDriverOptions &options, const FormattingOptions &, std::string source);
// Assembles the lines held by the context.
DriverResult assemble_riscv(const asmb::DebugLineFiles &debug_files, riscv::Extensions extensions,
                            const FormattingOptions &, std::unique_ptr<asmb::Context> context);
DriverResult assemble_pep10(const Pep10DriverOptions &options, const FormattingOptions &, std::string source);
// Assembles the lines held by the context. The result takes ownership of it.
DriverResult assemble_pep10(const asmb::DebugLineFiles &debug_files, const FormattingOptions &,
                            std::unique_ptr<asmb::Context> context);
DriverResult assemble_pep9(const Pep9DriverOptions &options, const FormattingOptions &, std::string source);

// Defines each external symbol (e.g., from the command line) as a weak constant.
void inject_symdefs(std::span<const std::pair<std::string, u32>> symdefs, core::symbol::SymbolTable &symtab,
                    u8 byte_width);

} // namespace pepp::tc
