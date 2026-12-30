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
#include <algorithm>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>
#include "core/formats/elf/packed_input_group.hpp"
#include "core/link/common_symbols.hpp"
#include "core/link/diagnostics.hpp"
#include "core/link/entry.hpp"
#include "core/link/file_name.hpp"
#include "core/link/link_context.hpp"
#include "core/link/link_options.hpp"
#include "core/link/link_view.hpp"
#include "core/link/map_file.hpp"
#include "core/link/output_file.hpp"
#include "core/link/riscv_file_info.hpp"
#include "core/link/section_layout.hpp"
#include "core/link/section_placements.hpp"
#include "core/link/symbol_definitions.hpp"
#include "core/link/symbol_resolution.hpp"

namespace pepp::link {

// Run every step of the linker for the given options, stopping at the first Fatal diagnostic.
// Check ok() before using the result.
LinkContext do_link(LinkOptions &&options);

// Move the output from temporary to path and mark it executable if the link has no errors, or if keep_on_error and no
// Fatal errors. Otherwise, delete it. If only temporary is nullopt, copy the anonymous output to path instead.
void close_output(LinkContext &context, const std::optional<std::filesystem::path> &path,
                  const std::optional<std::filesystem::path> &temporary, bool keep_on_error);

// The steps of do_link that run once the inputs are in a group.
// TODO: still missing many steps.
template <bts::ElfBits B, bts::ElfEndian E>
void link_group(LinkContext &context, bts::PackedInputElfGroup<B, E> &group, const LinkOptions &options) {
  auto &diagnostics = context.diagnostics;
  auto &input_symbols = context.input_symbols;
  auto &liveness = context.liveness;
  /*
   * Symbol resolution passes
   */
  // TODO: handle wrapped symbols, --retain-symbol-files prior to symbol resolution.
  if (auto gathered = gather_symbols(diagnostics, group); !gathered) return;
  else input_symbols = std::move(*gathered);

  // Resolve symbols in two passes. populate_group() set each file's initial liveness.
  // The first pass picks the best definition of each symbol and marks an archive member live if a live file uses it.
  // Only archive members can be lazy, so this pass can be skipped without archives. Discard this pass's diagnostics so
  // that an unused lazy member's undefined references are not errors.
  if (std::ranges::find(liveness, Liveness::Lazy) != liveness.end()) {
    Diagnostics discarded;
    mark_live_objects(input_symbols, resolve_symbols(discarded, input_symbols, liveness), liveness);
    std::ranges::replace(liveness, Liveness::Lazy, Liveness::Excluded);
  }
  // TODO: Merge COMDAT groups.
  // The second pass leaves out the archive members excluded by the first pass, so their conflicts are not errors.
  context.symbols = resolve_symbols(diagnostics, input_symbols, liveness);
  replace_common_symbols(diagnostics, group, input_symbols, context.symbols);

  /*
   * Inspect special sections
   */
  // TODO: parse .eh_frame, .sframe sections
  // TODO: handle mergeable sections
  if (false /*relocatable*/) {
    // TODO: create linker synthetic sections
    // TODO: mark undefined symbols as imports
    // TODO: compute section sizes, organize output sections to mimimize segment count
    // TODO: construct output symtab / .eh_frame / .sframe
    // TODO: create relocations, COMDAT groups
    // TODO: the great bit-copya
    return;
  } else {
    // TODO: compute import / export flags for each symbol
    // TODO: create synthetic sections for the output, synthetic symbols
    // TODO: validate no undefined symbols (if shlib), multiple definitions
    // TODO: garbage collection, identical-code-folding
    // Needed so that orphans can be inserted among assignments from any SECTIONS command.
    auto &sections = tc::ldscript::merge_sections(context.script);
    // Assign the live files' sections to the output sections, inserting output sections for orphans.
    context.placements = place_sections(group, liveness, sections);
    /*Output sections are now frozen*/
    // TODO: handle --section-align for over-aligning sections
    // TODO: mark undefined symbols as imports
    /*Symbol tables are now frozen*/
    // TODO: raise errors for --require-defined poiting to undef symbol.
    // TODO: apply sorting to array sections: .init_array, ._fini_array, .ctors, .dtors
    // TODO: shuffle sections
    // TODO: fill .dynstr from .dynsym
    // TODO: extra got/plt/dynsym/etc entries from relocations
    // TODO: sort output sections to minimize segment count
    // TODO: separate debug info??
    // Assign addresses to the output sections and offsets to their members.
    const auto absolute_symbol = [&](std::string_view name) {
      return absolute_symbol_value(group, input_symbols, context.symbols, liveness, name);
    };
    const auto machine = machine_of(group);
    const u64 max_page_size = options.max_page_size != 0 ? options.max_page_size : bts::max_page_size(machine);
    if (tc::ldscript::uses_sizeof_headers(sections)) sections.sizeof_headers = reserved_header_size;
    lay_out_sections(diagnostics, group, *context.placements, sections, absolute_symbol, max_page_size);
    check_section_addresses(diagnostics, sections, bts::address_bits(machine, B));
    // TODO: linker-generated section contents
    // TODO: emit relocations, symtab, strtab, shstrtab, etc
    // TODO: apply linker relaxation, remove redundant thunks. This can adjust the output layout
    /*Memory layout fixed / all symbol addresses are correct*/
    // TODO: compress relevant sections, ensure thunks are coalesced
    /*Memory layout and file layout are fixed*/
    // Compute the file layout, copy the input sections into the output file, then apply relocations there.
    // Errors other than Fatal still produce an output, so that a listing can show the linked addresses.
    if (context.diagnostics.count(Severity::Fatal) > 0) return;
    const auto outputs = output_sections(sections);
    LinkView<B, E> link{group, liveness, input_symbols, context.symbols, *context.placements, outputs};
    link.definitions = (context.definitions = resolved_symbol_definitions(link));
    if (machine == bts::ElfMachineType::EM_RISCV) {
      const auto infos = riscv_file_infos(group, liveness);
      link.e_flags = merge_e_flags(diagnostics, infos);
      link.riscv_attributes = merge_riscv_attributes(diagnostics, infos);
    } else link.e_flags = group.file(bts::ElfFileID(1)).header.e_flags;
    context.summary = std::make_unique<InputSummary>(summarize_inputs(link));
    if (options.output) link.output_path = options.output->string();
    const auto entry = entry_address(diagnostics, link, context.script, options.entry, sections);
    const auto temporary = options.output ? std::optional(temporary_output(*options.output)) : std::nullopt;
    context.output = create_executable_output(diagnostics, link, sections, entry, max_page_size, temporary);
    if (options.map) write_link_map(context, *options.map);
    close_output(context, options.output, temporary, options.noinhibit_exec);
  }
}
} // namespace pepp::link
