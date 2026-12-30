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

#include <optional>
#include <utility>
#include "core/compile/source/seekable.hpp"
#include "core/driver/asmb_driver.hpp"
#include "core/langs/asmb/debug_line.hpp"
#include "core/langs/asmb/listing.hpp"
#include "core/langs/asmb/macros.hpp"
#include "core/langs/asmb_riscv/object_code.hpp"
#include "core/langs/asmb_riscv/parser.hpp"
#include "core/langs/asmb_riscv/text_format.hpp"

namespace pepp::tc {

namespace {
// Assembles the lines in the result's context.
DriverResult assemble_context(DriverResult result, const asmb::DebugLineFiles &debug_files,
                              riscv::Extensions extensions, const FormattingOptions &formatting) {
  auto &ctx = *result.context;
  const auto program = ctx.lines();
  if (formatting.source) result.formatted_source = asmb_riscv::format_source(program);

  std::optional<asmb::MacroComments> comments;
  if (formatting.listings.contains(asmb::ListingKind::Assembler))
    comments = asmb::MacroComments{asmb_riscv::format_as_columns, '#', ", ",
                                   formatting.listing_options.list_macro_definitions};
  const auto expanded = asmb::flatten_macros(ctx, program, comments);
  auto flattened = asmb::flatten_functions(expanded);
  // Leave the flattened lines unchanged, since the listing shows them.
  const auto allocated = asmb_riscv::allocate_commons(result.diagnostics, ctx, flattened);
  auto split = asmb_riscv::split_to_sections(result.diagnostics, allocated);
  if (result.diagnostics.count(Severity::Fatal) > 0) return result;

  auto addresses = asmb_riscv::assign_addresses(result.diagnostics, split.grouped_ir, *ctx.symbol_table());
  if (result.diagnostics.count(Severity::Fatal) > 0) return result;
  asmb::assign_symbol_sizes(result.diagnostics, flattened, *ctx.symbol_table());
  asmb_riscv::copy_symbol_attributes(flattened);
  auto object_code = asmb_riscv::to_object_code(result.diagnostics, addresses, split.grouped_ir, *ctx.symbol_table());
  if (result.diagnostics.count(Severity::Fatal) > 0) return result;
  const auto format = [](const MachineIR &line) { return asmb_riscv::format_source(&line); };
  std::vector<asmb::Listing> listings;
  for (const auto kind : formatting.listings) {
    if (kind != asmb::ListingKind::Assembler)
      result.diagnostics.add_message(support::LocationInterval{}, "RISC-V lacks a requested listing, so it was skipped",
                                     Severity::Warning);
    else
      listings.push_back(layout_listing(kind, asmb_riscv::listing_style, listing_file(debug_files, kind, ".lst"),
                                        flattened, addresses, format));
  }
  auto files = debug_files;
  files.context = &ctx;
  // After flattening, so that a definition inside an expansion has its instantiation's line.
  result.set_elf(asmb_riscv::to_elf(split.grouped_ir, addresses, object_code, *ctx.symbol_table(), files,
                                    asmb::defined_macros(program), listings));
  asmb_riscv::write_idents(*result.unchecked_elf(), flattened);
  asmb_riscv::write_attributes(*result.unchecked_elf(), flattened, extensions);
  for (auto &listing : listings) result.listings.emplace(listing.kind, std::move(listing));
  return result;
}
} // namespace

DriverResult assemble_riscv(const RISCVDriverOptions &options, const FormattingOptions &formatting,
                            std::string source) {
  DriverResult result;
  result.context = std::make_unique<asmb::Context>(options.macros);
  auto &ctx = *result.context;
  const auto file = ctx.sources().find_or_add(std::string{source_unit_name(options.debug_files)});
  auto rv_parser = asmb_riscv::Parser(ctx, support::SeekableData{source}, file);
  inject_symdefs(options.symdefs, *ctx.symbol_table(), 4);

  rv_parser.parse(result.diagnostics);
  if (result.diagnostics.count(Severity::Fatal) > 0) return result;
  return assemble_context(std::move(result), options.debug_files, options.extensions, formatting);
}

DriverResult assemble_riscv(const asmb::DebugLineFiles &debug_files, riscv::Extensions extensions,
                            const FormattingOptions &formatting, std::unique_ptr<asmb::Context> context) {
  DriverResult result;
  result.context = std::move(context);
  return assemble_context(std::move(result), debug_files, extensions, formatting);
}

} // namespace pepp::tc
