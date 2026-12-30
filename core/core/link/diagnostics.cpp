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

#include "core/link/diagnostics.hpp"
#include <algorithm>

namespace {
using namespace pepp::link;

std::string_view to_string(LinkCode code) {
  switch (code) {
  case LinkCode::NoInputs: return "no ELF input files";
  case LinkCode::MaxDepthExceeded: return "linker script INCLUDE depth exceeded";
  case LinkCode::BadScript: return "malformed linker script";
  case LinkCode::UnparsedScript: return "linker script was not parsed";
  case LinkCode::BadExpression: return "invalid linker script expression";
  case LinkCode::ForwardReference: return "invalid forward reference in linker script expression";
  case LinkCode::LocationCounterBackwards: return "cannot move location counter backwards";
  case LinkCode::LayoutDidNotConverge: return "output section layout did not converge";
  case LinkCode::NoEntrySymbol: return "cannot find entry symbol";
  case LinkCode::CannotWriteOutput: return "cannot write output file";
  case LinkCode::BadLayout: return "cannot lay out the output's segments";
  case LinkCode::AddressOverflow: return "address does not fit in the output's ELF class";
  case LinkCode::SectionOverlap: return "sections overlap";
  case LinkCode::IncompatibleABI: return "incompatible ABI";
  case LinkCode::IgnoredAttribute: return "attribute ignored";
  }
  return "unknown error";
}
using pepp::bts::ArchiveError, pepp::bts::InputGroupError;
std::string_view to_string(InputGroupError::Code code) { return InputGroupError::to_string(code); }
std::string_view to_string(ArchiveError::Code code) { return ArchiveError::to_string(code); }
std::string_view to_string(SymbolCode code) {
  using enum SymbolCode;
  switch (code) {
  case BadStringTable: return "symbol table's string table does not exist";
  case BadFirstGlobal: return "symbol table's sh_info is out-of-bounds";
  case LocalAfterFirstGlobal: return "local symbol after sh_info";
  case GlobalBeforeFirstGlobal: return "non-local symbol before sh_info";
  case LocalOnlyType: return "non-local file or section symbol";
  case MultipleDefinition: return "multiple definition";
  case TlsMismatch: return "thread-local and non-thread-local symbols share a name";
  case TlsCommon: return "thread-local common symbols are not supported";
  case Undefined: return "undefined symbol";
  }
  return "unknown error";
}
std::string_view to_string(RelocationCode code) {
  using enum RelocationCode;
  switch (code) {
  case NotRela: return "relocations without addends are not supported";
  case UnsupportedType: return "unsupported relocation type";
  case Truncated: return "relocation truncated to fit";
  case BadOffset: return "relocation offset is outside of its section";
  case NoSymbolAddress: return "relocation against a symbol without an address";
  case Misaligned: return "relocation value is misaligned";
  case NeedsRelaxation: return "linker relaxation is not supported, so assemble the file with -mno-relax";
  case Unpaired: return "relocation is missing its paired relocation";
  }
  return "unknown error";
}

} // namespace

std::string_view pepp::link::to_string(const DiagnosticCode &code) {
  return std::visit([](auto value) { return ::to_string(value); }, code);
}

std::size_t pepp::link::Diagnostics::count(Severity minimum) const {
  return std::ranges::count_if(_entries, [minimum](const Diagnostic &entry) { return entry.severity >= minimum; });
}
