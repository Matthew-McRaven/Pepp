/*
 * Copyright (c) 2026. Stanley Warford, Matthew McRaven
 *  This program is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, either version 3 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */
#include "core/langs/asmb/object/object_code.hpp"
#include <algorithm>
#include <limits>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include "core/compile/ir_machine/line/comment.hpp"
#include "core/compile/ir_machine/line/directive.hpp"
#include "core/compile/ir_machine/line/empty.hpp"
#include "core/compile/ir_machine/line/function.hpp"
#include "core/compile/ir_machine/line/macro.hpp"
#include "core/compile/ir_machine/line/symbol.hpp"
#include "core/compile/symbol/entry.hpp"
#include "core/compile/symbol/symbol_table.hpp"
#include "core/langs/asmb/object/object_code_error.hpp"
#include "core/langs/asmb/object/relocatable_value.hpp"
#include "fmt/format.h"

namespace {
using namespace pepp::tc;

bool reject(DiagnosticTable &diag, const MachineIR &line, std::string message) {
  diag.add_message(line.location, std::move(message), Severity::Error);
  return false;
}

// Returns false for a line which does not force a section to exist (e.g., a comment).
bool needs_section(const MachineIR &line) {
  const auto type = line.type();
  return type != EmptyLine::TYPE && type != CommentLine::TYPE && type != FileDirective::TYPE &&
         type != LocDirective::TYPE;
}

// Returns true for a .ORG directive, but not for a .BURN.
bool is_org(const MachineIR &line) {
  return line.type() == OrgDirective::TYPE && static_cast<const OrgDirective &>(line).which == OrgDirective::Which::ORG;
}

// Appends a section which takes the pending lines, and returns it.
asmb::Section &append_section(std::vector<asmb::Section> &sections, const asmb::SectionDescriptor &desc,
                              std::vector<MachineIR *> &pending) {
  sections.push_back({.descriptor = desc, .lines = std::move(pending)});
  pending.clear();
  return sections.back();
}

// Returns the section for a .SECTION directive, appending it if new. Reports changed flags.
asmb::Section &find_or_append_section(DiagnosticTable &diag, std::vector<asmb::Section> &sections,
                                      std::vector<MachineIR *> &pending, const SectionDirective &directive,
                                      bool (*is_special_section)(std::string_view name)) {
  const auto name = std::string(directive.name);
  const auto existing = std::ranges::find_if(sections, [&](const auto &s) { return s.descriptor.name == name; });
  if (existing == sections.end()) {
    asmb::SectionDescriptor desc{.name = name, .flags = directive.flags};
    desc.section_index = desc.section_base_index + sections.size();
    return append_section(sections, desc, pending);
  } else if (existing->descriptor.flags != directive.flags) {
    // As in GNU as, only warn for a special section.
    const auto severity = is_special_section(name) ? Severity::Warning : Severity::Fatal;
    diag.add_message(directive.location, to_string(asmb::ObjectCodeError::Section_FlagsChanged, name), severity);
  }
  return *existing;
}

// Reports the line's symbol if it is multiply defined.
void report_multiply_defined(DiagnosticTable &diag, const MachineIR &line) {
  const auto *declaration = line.typed_attribute<SymbolDeclaration>();
  if (!declaration || declaration->entry->is_singly_defined()) return;
  const auto name = std::string(declaration->entry->name);
  diag.add_message(line.location, to_string(asmb::ObjectCodeError::Symbol_MultiplyDefined, name), Severity::Fatal);
}

// Hides the object code of every "Z" section from the listing.
void suppress_zeroed_object_code(std::vector<asmb::Section> &sections) {
  for (auto &[desc, ir] : sections)
    if (desc.flags.z)
      for (auto *line : ir) asmb::suppress_object_code(*line);
}

// Sets the symbol of the line's "." to the address, if the line has one.
void assign_location_counter(const MachineIR &line, u16 section, u32 address) {
  const auto *counter = line.typed_attribute<LocationCounterDeclaration>();
  // An alias of the line's label already has the address.
  if (!counter || std::holds_alternative<pepp::core::symbol::Alias>(counter->entry->value)) return;
  counter->entry->value = pepp::core::symbol::Location{.section = section, .address = address};
}

// Assigns the address to a symbol-only line and its symbol, both with size 0.
void assign_label_address(asmb::AddressTable &addresses, const SymbolLine &line, u16 section,
                          const asmb::SectionDescriptor &desc, u32 base_address) {
  addresses.container.emplace_back(
      &line, asmb::AddressRange{.address = base_address, .size = 0, .section = desc.section_index});
  line.symbol.entry->value = pepp::core::symbol::Location{.section = section, .address = base_address};
}

// Pads the section to a .ORG's target and returns the new location counter. Reports a backwards .ORG and skips it.
u32 pad_to_org(DiagnosticTable &diag, asmb::AddressTable &addresses, const OrgDirective &line,
               asmb::SectionDescriptor &desc, u32 base_address) {
  const auto target = static_cast<u32>(asmb::immediate_value(line.argument));
  if (target < base_address) {
    diag.add_message(
        line.location,
        to_string(asmb::ObjectCodeError::Org_Backwards, fmt::format("from {:#x} to {:#x}", base_address, target)),
        Severity::Error);
    return base_address;
  }
  // Pad to the target, so that offsets into the section's object code equal its addresses.
  const u32 padding = target - base_address;
  if (padding > 0)
    addresses.container.emplace_back(
        &line, asmb::AddressRange{.address = base_address, .size = padding, .section = desc.section_index});
  desc.byte_count += padding;
  return target;
}

// Gives a line's location to its own label and to each preceding label, and then clears the preceding labels.
void set_label_locations(const MachineIR &line, const pepp::core::symbol::Location &location,
                         std::vector<pepp::core::symbol::Entry *> &preceding_labels) {
  for (auto *symbol : preceding_labels) symbol->value = location;
  preceding_labels.clear();
  if (const auto *declaration = line.typed_attribute<SymbolDeclaration>()) declaration->entry->value = location;
}

// Returns true if the total section size fits the address space and sh_size, otherwise reports a fatal error.
bool check_total_size(DiagnosticTable &diag, const std::vector<asmb::Section> &prog, u64 address_space) {
  // A 32-bit ELF sh_size holds at most 2^32 - 1.
  const u64 limit = std::min<u64>(address_space, std::numeric_limits<u32>::max());
  // Z sections occupy addresses, so add their sizes too.
  u64 total = 0;
  for (const auto &[desc, ir] : prog) total += desc.byte_count;
  if (total <= limit) return true;
  using support::Location;
  // No one line is at fault, so the error covers the whole file.
  diag.add_message(support::LocationInterval(Location(0, 0), Location(Location::MAX, Location::MAX)),
                   to_string(asmb::ObjectCodeError::ObjectCode_TooLarge, std::to_string(limit)), Severity::Fatal);
  return false;
}
} // namespace

std::vector<pepp::tc::asmb::Section>
pepp::tc::asmb::split_to_sections(DiagnosticTable &diag, std::span<MachineIR *const> prog,
                                  const SectionDescriptor &initial_section,
                                  bool (*is_special_section)(std::string_view name)) {
  std::vector<Section> ret;
  Section *active = nullptr;
  // Lines seen before any section exists. The first section starts with them.
  std::vector<MachineIR *> pending;

  for (auto *line : prog) {
    if (!active && !needs_section(*line)) {
      pending.emplace_back(line);
      continue;
    } else if (!active && line->type() != SectionDirective::TYPE)
      active = &append_section(ret, initial_section, pending);

    switch (line->type()) {
    case SectionDirective::TYPE: {
      const auto &directive = static_cast<const SectionDirective &>(*line);
      active = &find_or_append_section(diag, ret, pending, directive, is_special_section);
      break;
    }
    case AlignDirective::TYPE: {
      const auto alignment = static_cast<u32>(static_cast<const AlignDirective &>(*line).alignment());
      active->descriptor.alignment = std::max(active->descriptor.alignment, alignment);
      break;
    }
    // Never list a .ORG's padding.
    case OrgDirective::TYPE:
      if (is_org(*line)) suppress_object_code(*line);
      break;
    case InlineMacroDefinition::TYPE: [[fallthrough]];
    case MacroInstantiation::TYPE: throw std::logic_error("Cannot perform code generation on macros");
    case MachineFunction::TYPE: throw std::logic_error("Cannot perform code generation on function nodes");
    default: break;
    }

    report_multiply_defined(diag, *line);
    active->lines.emplace_back(line);
  }

  // No line needed a section, so create one to keep the pending lines in the listing.
  if (!pending.empty()) append_section(ret, initial_section, pending);
  suppress_zeroed_object_code(ret);
  return ret;
}

void pepp::tc::asmb::suppress_object_code(MachineIR &line) {
  using namespace bits;
  line.line_flags |= MachineIR::Flags::ObjectCodeSuppressed;
}

pepp::tc::asmb::AddressTable pepp::tc::asmb::assign_addresses(DiagnosticTable &diag, std::vector<Section> &prog,
                                                              u64 address_space, bool (*is_code)(const MachineIR &)) {
  using pepp::core::symbol::Location;

  // Every line gets at most one entry, so the table never reallocates.
  size_t line_count = 0;
  for (const auto &[desc, ir] : prog) line_count += ir.size();
  AddressTable ret;
  ret.container.reserve(line_count);

  for (u16 section = 0; section < prog.size(); ++section) {
    auto &[sec_desc, ir] = prog[section];
    u32 base_address = 0;
    sec_desc.byte_count = 0;
    // Labels which take the location of the next line with a size, unless a .ORG comes first.
    std::vector<pepp::core::symbol::Entry *> preceding_labels;
    for (const auto *line : ir) {
      switch (line->type()) {
      case SymbolLine::TYPE: {
        const auto &label = static_cast<const SymbolLine &>(*line);
        assign_label_address(ret, label, section, sec_desc, base_address);
        preceding_labels.push_back(label.symbol.entry);
        continue;
      }
      case OrgDirective::TYPE: {
        if (!is_org(*line)) break;
        preceding_labels.clear();
        const auto &org = static_cast<const OrgDirective &>(*line);
        base_address = pad_to_org(diag, ret, org, sec_desc, base_address);
        continue;
      }
      // Give the "." in ".-f" the byte_count, since base_address wraps to 0 at the end of a full Pep section.
      case SizeDirective::TYPE: assign_location_counter(*line, section, sec_desc.byte_count); continue;
      // The parser sets an equate's value, so assign only its location counter.
      case EquateDirective::TYPE: assign_location_counter(*line, section, base_address); continue;
      default: break;
      }

      const auto size = line->object_code_size(base_address);
      if (!size) continue;
      ret.container.emplace_back(
          line,
          AddressRange{.address = base_address, .size = static_cast<u32>(*size), .section = sec_desc.section_index});
      assign_location_counter(*line, section, base_address);
      const Location location{
          .section = section, .address = base_address, .size = static_cast<u32>(*size), .is_code = is_code(*line)};
      set_label_locations(*line, location, preceding_labels);
      base_address = static_cast<u32>((u64{base_address} + *size) % address_space);
      sec_desc.byte_count += *size;
    }
  }

  // The table is keyed by the line pointer, so lookups work only after this sort.
  std::ranges::sort(ret.container, {}, &std::pair<const MachineIR *, AddressRange>::first);
  return ret;
}

std::optional<pepp::tc::asmb::ProgramObjectCodeResult>
pepp::tc::asmb::detail::allocate_object_code(DiagnosticTable &diag, const std::vector<Section> &prog,
                                             u64 address_space) {
  if (!check_total_size(diag, prog, address_space)) return std::nullopt;
  ProgramObjectCodeResult ret;
  ret.relocations.resize(prog.size());
  ret.section_slices.reserve(prog.size());
  const auto storage = std::make_shared<pepp::bts::BlockStorage>();
  for (const auto &[desc, ir] : prog) {
    // A Z section has no bytes in ELF.
    const u64 size = desc.flags.z ? 0 : desc.byte_count;
    const auto offset = storage->allocate(size);
    ret.section_slices.emplace_back(storage, offset, size);
  }
  return ret;
}

bool pepp::tc::asmb::validate_value(DiagnosticTable &diag, const MachineIR &line, expr::Value value,
                                    ArgumentConstraint constraint) {
  using E = ObjectCodeError;
  if (!aligned(value, constraint)) return reject(diag, line, to_string(E::Argument_OddOffset));
  else if (!satisfies(value, constraint))
    return reject(diag, line, to_string(E::Argument_ValueDoesNotFit, to_string(constraint)));
  return true;
}

namespace {
// Returns the value of a constant or of "end - start [+ constant]" within one section, otherwise an error message.
std::expected<pepp::tc::expr::Value, std::string> size_of(const pepp::tc::SizeDirective &directive,
                                                          const pepp::core::symbol::SymbolTable &symtab) {
  using E = pepp::tc::asmb::ObjectCodeError;
  const auto name = directive.symbol->name;
  const auto &operand = directive.size;
  if (directive.symbol->is_undefined()) return std::unexpected(to_string(E::Size_UndefinedSymbol, name));

  const auto not_constant = std::unexpected(to_string(E::Size_NotConstant, name));
  const auto value = pepp::tc::asmb::evaluate_as_relocatable(operand, symtab);
  if (!value)
    return std::unexpected(pepp::tc::asmb::evaluation_error_message(operand, value.error(), not_constant.error()));
  else if (value->is_absolute()) return value->constant;
  else if (value->function || !value->sub_symbol) return not_constant;
  const auto *end = value->add_symbol, *start = value->sub_symbol;
  const auto *end_location = location_of(*end), *start_location = location_of(*start);
  if (!end_location || !start_location || end_location->section != start_location->section) return not_constant;
  const u64 difference = numeric_value(*end) - numeric_value(*start) + value->constant.as_signed();
  return pepp::tc::expr::Value{difference, {64, pepp::tc::expr::Signedness::Signed}};
}
} // namespace

void pepp::tc::asmb::assign_symbol_sizes(DiagnosticTable &diag, std::span<MachineIR *const> lines,
                                         const core::symbol::SymbolTable &symtab) {
  // The width of st_size in a 32-bit ELF file.
  static constexpr ArgumentConstraint st_size_constraint{32, expr::Signedness::Unsigned};
  for (const auto *line : lines) {
    if (line->type() != SizeDirective::TYPE) continue;
    const auto &directive = static_cast<const SizeDirective &>(*line);
    const auto size = size_of(directive, symtab);
    if (!size) reject(diag, *line, size.error());
    else if (validate_value(diag, *line, *size, st_size_constraint)) directive.symbol->declared_size = size->bits;
  }
}
