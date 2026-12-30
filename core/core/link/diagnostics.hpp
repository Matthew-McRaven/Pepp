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
#include <cstddef>
#include <string>
#include <string_view>
#include <variant>
#include <vector>
#include "core/compile/diagnostic/severity.hpp"
#include "core/compile/source/location.hpp"
#include "core/ds/opaque_handle.hpp"
#include "core/formats/elf/packed_input_group.hpp"

namespace pepp::link {
using tc::Severity;

// Index of a symbol in InputSymbols. 0 is STN_UNDEF.
using InputSymbolID = bts::OpaqueHandle<struct InputSymbolTag, u32>;
consteval void allow_opaque_handle_add(InputSymbolID);
consteval void allow_opaque_handle_increment(InputSymbolID);

// Errors from the linker's own passes.
enum class LinkCode : u8 {
  // No input provides an ELF file from which to take the class and byte order.
  NoInputs,
  // A linker script failed to parse. The subject is a ScriptMessage.
  BadScript,
  // parse_scripts() likely has a cycle amongsts its linker scripts. The subject is a ScriptMessage.
  MaxDepthExceeded,
  // A pass received a linker script not parsed by parse_scripts().
  UnparsedScript,
  // A linker script expression could not be evaluated. The subject is a ScriptMessage.
  BadExpression,
  // A linker script expression reads the address of an output section placed later. The subject is a ScriptMessage.
  ForwardReference,
  // An assignment moved the location counter backwards within an output section. The subject is a ScriptMessage.
  LocationCounterBackwards,
  // Output section sizes kept changing between layout passes, so the last pass's layout was kept. The subject is a
  // ScriptMessage listing those sections.
  LayoutDidNotConverge,
  // The entry symbol is not defined, so the entry point is another address. The subject is an EntryFallback.
  NoEntrySymbol,
  // The output file could not be created or mapped. The subject is a ScriptMessage with the offending file.
  CannotWriteOutput,
  // The output sections cannot be arranged into segments. The subject is a ScriptMessage with the output file.
  BadLayout,
  // An output section ends past the machine's address space, or an entry point or file offset does not fit in the
  // output's ELF class. The subject is an OutsideAddressSpace for a section, otherwise a ScriptMessage.
  AddressOverflow,
  // Two allocated output sections share an address. The subject is an OverlappingSections.
  SectionOverlap,
  // The output cannot satisfy the ABI or ISA string of a file. The subject is a ScriptMessage.
  IncompatibleABI,
  // The output omits an attribute of a file. The subject is a ScriptMessage.
  IgnoredAttribute,
};

// Errors during symbol resolution.
enum class SymbolCode : u8 {
  // sh_link does not point to a valid string table.
  BadStringTable,
  // sh_info is greater than the number of symbols in the table.
  BadFirstGlobal,
  LocalAfterFirstGlobal,
  GlobalBeforeFirstGlobal,
  // A non-local STT_FILE or STT_SECTION.
  LocalOnlyType,
  // Two strong definitions.
  MultipleDefinition,
  // A symbol is defined as TLS in one file and not in another.
  TlsMismatch,
  // A common symbol is thread-local. The subject is an InputElfSymbolHandle.
  TlsCommon,
  // A relocation referenced an undefined symbol.
  Undefined,
};

// Errors while applying relocations. The subject is a RelocationSite.
enum class RelocationCode : u8 {
  NotRela,
  // The relocation type is unknown for the file's machine.
  UnsupportedType,
  // The value does not fit in the bytes that the relocation writes.
  Truncated,
  // r_offset is outside of the section.
  BadOffset,
  // The symbol has no address (e.g., it is in a section that is not part of the output).
  NoSymbolAddress,
  Misaligned,
  // The relocation requires linker relaxation (e.g., R_RISCV_ALIGN).
  NeedsRelaxation,
  Unpaired,
};

using DiagnosticCode =
    std::variant<LinkCode, bts::InputGroupError::Code, bts::ArchiveError::Code, SymbolCode, RelocationCode>;
std::string_view to_string(const DiagnosticCode &code);

// Index into the inputs returned by parse_scripts(), for problems found before the input has a file ID.
using LinkInputID = bts::OpaqueHandle<struct LinkInputTag, u32>;
// A byte offset within an input file
struct LinkInputOffset {
  LinkInputID input;
  u32 offset = 0;
  bool operator==(const LinkInputOffset &) const = default;
};

// A problem with a linker script, which has no LinkInputID. If location is invalid, the problem is with the whole
// file. If message is empty, the diagnostic's code describes the problem.
struct ScriptMessage {
  std::string file;
  tc::support::LocationInterval location;
  std::string message;
  bool operator==(const ScriptMessage &) const = default;
};
struct SymbolConflict {
  InputSymbolID symbol, first;
  bool operator==(const SymbolConflict &) const = default;
};

// An entry point chosen because the entry symbol is missing.
struct EntryFallback {
  std::string symbol;
  u64 address = 0;
  bool operator==(const EntryFallback &) const = default;
};

// The target offset of a relocation applied to an input section. For NotRela, section is the relocation section.
struct RelocationSite {
  bts::InputElfSectionHandle section;
  u64 offset = 0;
  bool operator==(const RelocationSite &) const = default;
};

// A relocation against an undefined global symbol.
struct UndefinedReference {
  RelocationSite site;
  InputSymbolID symbol;
  bool operator==(const UndefinedReference &) const = default;
};

// The addresses spanned by an output section.
struct OutputSectionRange {
  std::string section;
  u64 start = 0, size = 0;
  bool operator==(const OutputSectionRange &) const = default;
};

// An output section did not fit in the target's address space.
struct OutsideAddressSpace {
  OutputSectionRange range;
  u8 address_bits = 0;
  bool operator==(const OutsideAddressSpace &) const = default;
};

// Two output sections whose load (LMA) or virtual (VMA) addresses overlap.
struct OverlappingSections {
  enum class Kind : u8 { LMA, VMA };
  OutputSectionRange later, earlier;
  Kind kind = Kind::VMA;
  bool operator==(const OverlappingSections &) const = default;
};

// What entity caused the error? monostate means the diagnostic can't be narrowed down to an item like a symbol or a
// file offset.
using DiagnosticSubject = std::variant<std::monostate, LinkInputID, LinkInputOffset, ScriptMessage,
                                       bts::InputElfSymbolHandle, InputSymbolID, SymbolConflict, EntryFallback,
                                       RelocationSite, UndefinedReference, OutsideAddressSpace, OverlappingSections>;

struct Diagnostic {
  Severity severity;
  DiagnosticCode code;
  DiagnosticSubject subject = {};
  bool operator==(const Diagnostic &) const = default;
};

// Errors and warnings sorted by insertion order.
class Diagnostics {
public:
  void add(Diagnostic diagnostic) { _entries.push_back(std::move(diagnostic)); }
  std::size_t size() const noexcept { return _entries.size(); }
  std::size_t count(Severity minimum) const;
  auto begin() const { return _entries.cbegin(); }
  auto end() const { return _entries.cend(); }
  void clear() { _entries.clear(); }
  bool empty() const noexcept { return _entries.empty(); }

private:
  std::vector<Diagnostic> _entries;
};

// Add each diagnostic of from that satisfies keep to to, in insertion order.
template <typename Predicate> void copy_diagnostics(const Diagnostics &from, Diagnostics &to, Predicate &&keep) {
  for (const auto &diagnostic : from)
    if (keep(diagnostic)) to.add(diagnostic);
}
} // namespace pepp::link
