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

#include "core/link/section_layout.hpp"
#include <algorithm>
#include <iterator>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>
#include "core/link/script_value.hpp"
#include "core/math/bitmanip/log2.hpp"
#include "fmt/format.h"

namespace {
namespace ld = pepp::tc::ldscript;
using pepp::link::LinkCode;
using pepp::link::ScriptContext;
using pepp::link::ScriptMessage;
using pepp::link::ScriptValue;
using pepp::link::Severity;

// Report an expression that could not be evaluated.
void report(pepp::link::Diagnostics &diagnostics, pepp::tc::support::LocationInterval where,
            const pepp::tc::expr::EvaluationError &error) {
  using enum pepp::tc::expr::UnaryError;
  const bool forward = error.code == pepp::tc::expr::ErrorCode{Symbol_InvalidForwardReference};
  const auto code = forward ? LinkCode::ForwardReference : LinkCode::BadExpression;
  diagnostics.add({Severity::Error, code, ScriptMessage{{}, where, error.message()}});
}

void apply_assignment(pepp::link::Diagnostics &diagnostics, ScriptContext &context, const ld::Assignment &assignment) {
  // TODO: Symbol values are not recorded yet. PROVIDE only takes effect for referenced symbols.
  using enum ld::Assignment::Kind;
  if (assignment.symbol != "." && (assignment.kind == Provide || assignment.kind == ProvideHidden)) return;
  const auto where = assignment.source_interval;
  auto value = evaluate(assignment.value, context);
  if (!value) return report(diagnostics, where, value.error());
  if (assignment.compound) {
    const auto combined = combine(*assignment.compound, location_counter(context), *value, context);
    if (!combined) {
      const auto message = pepp::tc::expr::to_string(combined.error());
      return diagnostics.add({Severity::Error, LinkCode::BadExpression, ScriptMessage{{}, where, message}});
    }
    value = *combined;
  }
  if (assignment.symbol != ".") return;

  if (!context.current) {
    context.dot = absolute(*value, context);
    return;
  }
  // Within an output section, a number is an offset from the section's address.
  const u64 start = context.memory_of(context.current).address;
  const u64 next = value->kind == ScriptValue::Kind::Number ? start + value->value : absolute(*value, context);
  if (next < context.dot) {
    const auto message =
        fmt::format("cannot move location counter backwards (from {:#x} to {:#x})", context.dot, next);
    return diagnostics.add({Severity::Error, LinkCode::LocationCounterBackwards, ScriptMessage{{}, where, message}});
  }
  context.dot = next;
}

// Place an output section and its members in memory.
void place_output(pepp::link::Diagnostics &diagnostics, ScriptContext &context,
                  pepp::link::SectionPlacements &placements, std::span<const u32> members,
                  const std::function<pepp::link::SectionExtent(pepp::bts::InputElfSectionHandle)> &extent_of,
                  ld::OutputSectionDescription &output) {
  using enum pepp::bts::SectionTypes;
  const auto is_assignment_to = [](const ld::OutputSectionDescription::Command &command, bool dot) {
    const auto *assignment = std::get_if<ld::Assignment>(&command);
    return assignment && (assignment->symbol == ".") == dot;
  };
  const bool assigns_dot =
      std::ranges::any_of(output.commands, [&](const auto &it) { return is_assignment_to(it, true); });
  const bool defines_symbols =
      std::ranges::any_of(output.commands, [&](const auto &it) { return is_assignment_to(it, false); });
  output.size = 0;
  // TODO: Sections placed in /DISCARD/ should not have been placed at all.
  if (output.name == "/DISCARD/") {
    output.empty = output.discard = true;
    return;
  }
  // Omit an output section whose members are all size 0, unless it assigns to the location counter.
  output.empty = !assigns_dot && !output.has_contents;
  // Non-allocated output sections are not part of the program's memory, so they start at 0 and do not move `.`.
  const auto alloc = static_cast<u64>(pepp::bts::SectionFlags::SHF_ALLOC);
  const bool allocated = output.type == SHT_NULL || (output.flags & alloc) != 0;
  const u64 saved_dot = context.dot;
  if (!allocated) context.dot = 0;
  // A previous pass may have lowered the alignment to match an explicit address.
  output.alignment = 1;
  for (const auto member : members)
    output.alignment = std::max(output.alignment, extent_of(placements.sections().handle(member)).alignment);
  output.vma = bits::align_up(context.dot, output.alignment);
  if (output.address) {
    if (const auto address = evaluate(*output.address, context)) {
      output.vma = absolute(*address, context);
      // ld does not round an explicit address up for alignment. Lower the section's alignment to the largest power of
      // 2 that divides the address. Later passes can complain about under-alignment.
      if (output.vma % output.alignment != 0) output.alignment = output.vma & (~output.vma + 1);
    } else report(diagnostics, output.source_interval, address.error());
  }
  output.placed = true;

  // Empty output sections retain their addresses for the benefit of their defined symbols.. Bail early for empty output
  // sections that don't interact with symbol assignment.
  if (output.empty && !defines_symbols) {
    context.dot = saved_dot;
    return;
  }

  context.dot = output.vma;
  context.current = output.id;
  auto next = members.begin();
  for (const auto &command : output.commands) {
    if (const auto *assignment = std::get_if<ld::Assignment>(&command))
      apply_assignment(diagnostics, context, *assignment);
    else {
      // Members are sorted by description, so this description's members come next.
      const auto id = std::get<ld::InputSectionDescription>(command).id;
      for (; next != members.end(); ++next) {
        if (placements.assignments()[*next].description != id) break;
        const auto extent = extent_of(placements.sections().handle(*next));
        context.dot = bits::align_up(context.dot, extent.alignment);
        placements.set_offset(*next, context.dot - output.vma);
        context.dot += extent.size;
      }
    }
  }
  output.size = context.dot - output.vma;
  context.current = {};
  if (!allocated) context.dot = saved_dot;
}
} // namespace

std::vector<ld::OutputSectionDescription *> pepp::link::output_sections(tc::ldscript::Sections &sections) {
  std::vector<ld::OutputSectionDescription *> ret(1, nullptr);
  for (auto &command : sections.commands)
    if (auto *output = std::get_if<ld::OutputSectionDescription>(&command)) {
      if (output->id.value >= ret.size()) ret.resize(output->id.value + 1, nullptr);
      ret[output->id.value] = output;
    }
  return ret;
}

std::vector<u64> pepp::link::lay_out_pass(Diagnostics &diagnostics, SectionPlacements &placements,
                                          const std::function<SectionExtent(InputElfSectionHandle)> &extent_of,
                                          const std::function<std::optional<u64>(std::string_view)> &absolute_symbol,
                                          u64 max_page_size, tc::ldscript::Sections &sections,
                                          std::span<const u64> seed) {
  const auto outputs = output_sections(sections);
  const auto members = placements.members();
  const auto find_section = [&outputs](std::string_view name) {
    for (const auto *output : outputs)
      if (output && output->name == name) return output->id;
    return OutputSectionID{};
  };
  // A section laid out earlier in this pass has its final size. Any other section reads its size from seed.
  std::vector<bool> finished(outputs.size(), false);
  const auto memory_of = [&](OutputSectionID id) {
    const auto *output = outputs.at(id.value);
    const u64 size = finished.at(id.value) ? output->size : id.value < seed.size() ? seed[id.value] : 0;
    return OutputMemory{output->placed, output->vma, size};
  };
  ScriptContext context{.find_section = find_section,
                        .memory_of = memory_of,
                        .absolute_symbol = absolute_symbol,
                        .max_page_size = max_page_size,
                        .sizeof_headers = sections.sizeof_headers};
  for (auto &command : sections.commands) {
    if (const auto *assignment = std::get_if<ld::Assignment>(&command))
      apply_assignment(diagnostics, context, *assignment);
    else {
      auto &output = std::get<ld::OutputSectionDescription>(command);
      place_output(diagnostics, context, placements, members.members(output.id), extent_of, output);
      finished.at(output.id.value) = true;
    }
  }
  std::vector<u64> ret(outputs.size(), 0);
  for (const auto *output : outputs)
    if (output) ret[output->id.value] = output->size;
  return ret;
}

void pepp::link::lay_out_sections(Diagnostics &diagnostics, SectionPlacements &placements,
                                  const std::function<SectionExtent(InputElfSectionHandle)> &extent_of,
                                  const std::function<std::optional<u64>(std::string_view)> &absolute_symbol,
                                  u64 max_page_size, tc::ldscript::Sections &sections) {
  // The first pass starts with 0-valued sizes. Its diagnostics (other than forward references) are ignored.
  Diagnostics first;
  auto previous = lay_out_pass(first, placements, extent_of, absolute_symbol, max_page_size, sections, {});
  copy_diagnostics(first, diagnostics, [](const Diagnostic &diagnostic) {
    return diagnostic.code == DiagnosticCode{LinkCode::ForwardReference};
  });
  // Repeat until no size changes. An acyclic graph takes at most |N| passes to converge.
  // Failure to converge means that there must be a cycle.
  Diagnostics latest;
  std::vector<u64> current;
  for (std::size_t pass = 0; pass < previous.size(); ++pass) {
    current = lay_out_pass(latest, placements, extent_of, absolute_symbol, max_page_size, sections, previous);
    // If sizes converged, stop iterating
    if (current == previous) break;
    latest.clear(), std::swap(previous, current);
  }
  // Copy the diagnostics from the most recent iteration into our final table
  copy_diagnostics(latest, diagnostics, [](const Diagnostic &) { return true; });
  // A SIZEOF cycle, or a size which depends on its section's address, may never converge.
  if (current != previous) {
    std::string changing;
    for (const auto *output : output_sections(sections))
      if (output && current[output->id.value] != previous[output->id.value])
        changing += (changing.empty() ? "" : ", ") + output->name;
    const ScriptMessage at{{}, {}, "cycle between sections " + changing + "?"};
    diagnostics.add({Severity::Warning, LinkCode::LayoutDidNotConverge, at});
  }
}

namespace {
using Output = ld::OutputSectionDescription;
using pepp::link::Diagnostics;

// TODO: Return the load address once AT is supported.
u64 lma(const Output *output) { return output->vma; }
u64 vma(const Output *output) { return output->vma; }
bool is_loadable(const Output *output) { return output->type != pepp::bts::SectionTypes::SHT_NOBITS; }

// Returns the non-empty output sections that occupy memory.
std::vector<const Output *> allocated_sections(const ld::Sections &sections) {
  using enum pepp::bts::SectionTypes;
  const auto alloc = static_cast<u64>(pepp::bts::SectionFlags::SHF_ALLOC);
  std::vector<const Output *> ret;
  for (const auto &command : sections.commands) {
    const auto *output = std::get_if<Output>(&command);
    if (!output || output->empty || output->discard || output->size == 0) continue;
    // While SHT_NULL sections are not allocated, treat them as-if they are for compatibility with ld.
    if (output->type == SHT_NULL || (output->flags & alloc) != 0) ret.push_back(output);
  }
  return ret;
}

// Report each output section that ends past 2^address_bits.
void check_address_space(Diagnostics &diagnostics, std::span<const Output *const> outputs, u8 address_bits) {
  // No u64 address is past a 64-bit address space.
  if (address_bits >= 64) return;
  const u64 limit = u64(1) << address_bits;
  for (const auto *output : outputs) {
    if (output->vma < limit && output->size <= limit - output->vma) continue;
    const pepp::link::OutsideAddressSpace subject{{output->name, output->vma, output->size}, address_bits};
    diagnostics.add({Severity::Error, LinkCode::AddressOverflow, subject});
  }
}

// Sort outputs by address and report any pairs which overlap.
void check_overlaps(Diagnostics &diagnostics, std::vector<const Output *> outputs, u64 (*address)(const Output *),
                    pepp::link::OverlappingSections::Kind kind) {
  std::ranges::stable_sort(outputs, {}, address);
  for (std::size_t it = 1; it < outputs.size(); ++it) {
    const auto *output = outputs[it], *previous = outputs[it - 1];
    if (address(output) >= address(previous) + previous->size) continue;
    const pepp::link::OverlappingSections subject{{output->name, address(output), output->size},
                                                  {previous->name, address(previous), previous->size}, kind};
    diagnostics.add({Severity::Error, LinkCode::SectionOverlap, subject});
  }
}
} // namespace

void pepp::link::check_section_addresses(Diagnostics &diagnostics, const tc::ldscript::Sections &sections,
                                         u8 address_bits) {
  auto allocated = allocated_sections(sections);
  check_address_space(diagnostics, allocated, address_bits);
  // Compare the sections with file contents by LMA and every section by VMA.
  std::vector<const Output *> loaded;
  std::ranges::copy_if(allocated, std::back_inserter(loaded), is_loadable);
  using enum OverlappingSections::Kind;
  check_overlaps(diagnostics, std::move(loaded), lma, LMA);
  check_overlaps(diagnostics, std::move(allocated), vma, VMA);
}
