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
#include <expected>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>
#include "core/driver/asmb_driver.hpp"
#include "core/driver/c_driver.hpp"
#include "core/formats/elf/packed_elf.hpp"
#include "core/link/diagnostics_describe.hpp"
#include "core/link/link_context.hpp"
#include "core/link/link_options.hpp"

namespace pepp::tc {

// A source file assembled into an ET_REL object.
struct AssemblySource {
  // Used in link diagnostics, the link map, and as the debug source name unless DebugLineFiles::source is set.
  std::string name;
  DriverOptions options;
  FormattingOptions formatting;
  std::string source;
};

// A C source file compiled into an ET_REL object for Pep/10.
struct CSource {
  // Diagnostics and the link map show this name, and debug info does too unless DebugLineFiles::source is set.
  std::string name;
  c::CompileOptions options;
  CDriverOptions driver_options;
  // Files for #include besides the standard headers.
  bts::InMemoryFilesystemProvider vfs;
  std::string source;
};

// The inputs linked into one ET_EXEC.
struct ExecutableSpec {
  std::vector<std::variant<AssemblySource, CSource>> sources;
  link::LinkOptions link;
};

// An assembler, compiler or linker message for the user.
struct SourceDiagnostic {
  // Indexes ExecutableSpec::sources.
  std::optional<std::size_t> source;
  // 1-based, or 0 if the message has no line.
  u32 line = 0;
  // Source or header of the line. Empty for a link message, whose line is in the source, or a message without a file.
  std::string_view file;
  Severity severity = Severity::Error;
  // Like the file name, valid only during the call to the visitor passed to ExecutableResult::for_each_diagnostic.
  std::string_view message;
};

struct ExecutableResult;
namespace detail {
// Returns the source index and 1-based line of a link diagnostic's relocation site, if known.
std::optional<std::pair<std::size_t, u32>> link_source_line(ExecutableResult &result,
                                                            const link::Diagnostic &diagnostic);
} // namespace detail

struct ExecutableResult {
  // Indexed like ExecutableSpec::sources.
  std::vector<DriverResult> assemblies;
  // Absent if any source failed to compile or assemble.
  std::optional<link::LinkContext> link;

  bool ok() const;
  // Nullptr if the link stopped with a fatal error, otherwise an ELF file.
  // Check ok() before trying to load and execute it.
  std::shared_ptr<const bts::AMemorySource> executable() const;
  bts::AnyInputElf open() const;
  // Translate rows of sources[index] (e.g., a listing's rows or ElfResult::source_lines) from section offsets to actual
  // memory addresses. Returns an error if there is no output or a row is in a discarded section.
  std::expected<std::vector<bts::LineRow>, std::string> linked_rows(std::size_t index,
                                                                    std::span<const bts::LineRow> rows) const;
  // Format a requested listing of sources[index] with linked addresses and bytes, even if the link has errors.
  std::expected<std::vector<std::string>, std::string> listing(std::size_t index,
                                                               asmb::ListingKind kind = asmb::ListingKind::Assembler);
  // Call visit(const SourceDiagnostic &) for every source's diagnostics in source order, then for the link's.
  template <typename Visitor> void for_each_diagnostic(Visitor &&visit);
};

template <typename Visitor> void ExecutableResult::for_each_diagnostic(Visitor &&visit) {
  for (std::size_t index = 0; index < assemblies.size(); ++index) {
    const auto &sources = assemblies[index].context->sources();
    for (const auto &[location, diagnostic] : assemblies[index].diagnostics) {
      const auto file = location.file ? sources.name(location.file) : std::string_view{};
      visit(SourceDiagnostic{index, location.physical_line(), file, diagnostic.severity, diagnostic.message});
    }
  }
  if (!link) return;
  for (const auto &diagnostic : link->diagnostics) {
    const auto message = link::describe(*link, diagnostic);
    SourceDiagnostic entry{std::nullopt, 0, {}, diagnostic.severity, message};
    if (const auto at = detail::link_source_line(*this, diagnostic)) entry.source = at->first, entry.line = at->second;
    visit(entry);
  }
}

// Compile or assemble every source as ET_REL. If no source has errors, link the objects. Throws where compile() does.
ExecutableResult assemble_and_link(ExecutableSpec spec);

} // namespace pepp::tc
