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

#include <memory>
#include <optional>
#include <string_view>
#include <utility>
#include "core/arch/pepx/asmb/pep10.hpp"
#include "core/arch/pepx/asmb/pep9.hpp"
#include "core/compile/macro/macro_table.hpp"
#include "core/compile/source/seekable.hpp"
#include "core/driver/asmb_driver.hpp"
#include "core/langs/asmb/debug_line.hpp"
#include "core/langs/asmb/ir_program.hpp"
#include "core/langs/asmb/listing.hpp"
#include "core/langs/asmb/macros.hpp"
#include "core/langs/asmb_pep/object_code.hpp"
#include "core/langs/asmb_pep/parser.hpp"
#include "core/langs/asmb_pep/text_format.hpp"

namespace pepp::tc {
namespace {
// Returns the file extension of a Pep listing, as in CS6E.
std::string_view extension(asmb::ListingKind kind) {
  switch (kind) {
  case asmb::ListingKind::Assembler: return ".pepl";
  case asmb::ListingKind::Hex: return ".peph";
  case asmb::ListingKind::Binary: return ".pepb";
  }
  return {};
}

// Assembles the lines already in the result's context.
DriverResult assemble_context(DriverResult result, const pep::Dialect &dialect, bts::ElfMachineType machine,
                              const asmb::DebugLineFiles &debug_files, const FormattingOptions &formatting) {
  auto &ctx = *result.context;
  const auto program = ctx.lines();
  if (formatting.source) result.formatted_source = asmb_pep::format_source(dialect, program);

  const auto expanded = asmb_pep::flatten_macros(ctx, program, !formatting.listings.empty(),
                                                 formatting.listing_options.list_macro_definitions);
  auto flattened = asmb::flatten_functions(expanded);
  auto split = asmb_pep::split_to_sections(result.diagnostics, flattened, *ctx.symbol_table());
  if (result.diagnostics.count(Severity::Fatal) > 0) return result;

  auto addresses = asmb_pep::assign_addresses(result.diagnostics, split.sections);
  if (result.diagnostics.count(Severity::Fatal) > 0) return result;
  asmb::assign_symbol_sizes(result.diagnostics, flattened, *ctx.symbol_table());
  auto object_code = asmb_pep::to_object_code(result.diagnostics, addresses, split.sections, *ctx.symbol_table());
  if (result.diagnostics.count(Severity::Fatal) > 0) return result;
  const auto format = [&](const MachineIR &line) { return asmb_pep::format_source(dialect, &line); };
  std::vector<asmb::Listing> listings;
  for (const auto kind : formatting.listings)
    listings.push_back(layout_listing(kind, asmb_pep::listing_style, listing_file(debug_files, kind, extension(kind)),
                                      flattened, addresses, format));
  auto files = debug_files;
  files.context = &ctx;
  // After flattening, so that a definition inside an expansion has its instantiation's line.
  result.set_elf(asmb_pep::to_elf(split.sections, addresses, object_code, *ctx.symbol_table(), split.mmios, files,
                                  asmb::defined_macros(program), machine, listings));
  for (auto &listing : listings) result.listings.emplace(listing.kind, std::move(listing));
  return result;
}

// The pipeline shared by every Pep architecture.
DriverResult assemble_pep(const pep::Dialect &dialect, bts::ElfMachineType machine,
                          const std::vector<std::pair<std::string, u32>> &symdefs, std::shared_ptr<MacroTable> macros,
                          const asmb::DebugLineFiles &debug_files, const FormattingOptions &formatting,
                          std::string source) {
  DriverResult result;
  result.context = std::make_unique<asmb::Context>(std::move(macros));
  auto &ctx = *result.context;
  const auto file = ctx.sources().find_or_add(std::string{source_unit_name(debug_files)});
  auto pep_parser = asmb_pep::Parser(ctx, support::SeekableData{source}, dialect, file);
  inject_symdefs(symdefs, *ctx.symbol_table(), 2);

  pep_parser.parse(result.diagnostics);
  if (result.diagnostics.count(Severity::Fatal) > 0) return result;
  return assemble_context(std::move(result), dialect, machine, debug_files, formatting);
}
} // namespace

DriverResult assemble_pep10(const Pep10DriverOptions &options, const FormattingOptions &formatting,
                            std::string source) {
  return assemble_pep(pep::pep10::dialect(), bts::ElfMachineType::EM_PEP10, options.symdefs, options.macros,
                      options.debug_files, formatting, std::move(source));
}

DriverResult assemble_pep10(const asmb::DebugLineFiles &debug_files, const FormattingOptions &formatting,
                            std::unique_ptr<asmb::Context> context) {
  DriverResult result;
  result.context = std::move(context);
  return assemble_context(std::move(result), pep::pep10::dialect(), bts::ElfMachineType::EM_PEP10, debug_files,
                          formatting);
}

DriverResult assemble_pep9(const Pep9DriverOptions &options, const FormattingOptions &formatting, std::string source) {
  return assemble_pep(pep::pep9::dialect(), bts::ElfMachineType::EM_PEP9, options.symdefs, nullptr, options.debug_files,
                      formatting, std::move(source));
}

} // namespace pepp::tc
