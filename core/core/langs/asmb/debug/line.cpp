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

#include "core/langs/asmb/debug/line.hpp"
#include <algorithm>
#include <filesystem>
#include "core/compile/ir_machine/attr/comment.hpp"
#include "core/compile/ir_machine/line/directive.hpp"
#include "core/compile/ir_machine/line/symbol.hpp"
#include "core/langs/asmb/context.hpp"
#include "core/langs/asmb/ir_program.hpp"

namespace {
using namespace pepp::tc;

// Returns a line table of a program, in section order. Omits lines without coordinates.
template <typename CoordinatesOf>
std::vector<pepp::bts::LineRow> line_rows(const std::vector<asmb::Section> &prog, const asmb::AddressTable &addrs,
                                          const CoordinatesOf &coordinates_of) {
  std::vector<pepp::bts::LineRow> ret;
  for (const auto &[desc, lines] : prog) {
    for (const auto &line : lines) {
      // A symbol-only line's size-0 entry would shadow the line it labels.
      if (line->type() == SymbolLine::TYPE) continue;
      const auto it = addrs.find(line);
      if (it == addrs.cend()) continue;
      const std::optional<asmb::DeclarationCoordinates> coordinates = coordinates_of(desc, *line);
      if (!coordinates) continue;
      ret.push_back({.line = coordinates->line,
                     .section = desc.section_index,
                     .start = it->second.address,
                     .end = u64(it->second.address) + it->second.size,
                     .file = coordinates->file});
    }
  }
  return ret;
}
} // namespace

pepp::tc::asmb::DeclarationCoordinates
pepp::tc::asmb::DebugFileTable::coordinates(const support::SourceLocation &location) {
  if (!_context || !location.file) return {1, location.physical_line()};
  const auto [file, line] = _context->line_directives().presumed_location(location.file, location.physical_line());
  return {file_number(file), line};
}

u32 pepp::tc::asmb::DebugFileTable::file_number(support::SourceFileID file) {
  const auto name = _context->sources().name(file);
  auto it = std::ranges::find(_names, name);
  if (it == _names.end()) it = _names.emplace(it, name);
  // File 0 repeats the source, so a name's file number is one more than its index.
  return static_cast<u32>(it - _names.begin()) + 1;
}

std::unordered_map<const pepp::tc::MachineIR *, pepp::tc::support::PresumedLocation>
pepp::tc::asmb::detail::loc_locations(const Context &context) {
  std::unordered_map<const MachineIR *, support::PresumedLocation> ret;
  std::optional<support::PresumedLocation> current;
  for_each_line(context.lines(), [&](const MachineIR *line) {
    if (line->type() == LocDirective::TYPE) {
      const auto *loc = static_cast<const LocDirective *>(line);
      current = support::PresumedLocation{context.files_by_number().at(loc->file), loc->line};
    }
    if (current) ret.emplace(line, *current);
  });
  return ret;
}

std::unordered_map<const pepp::tc::MachineIR *, u32>
pepp::tc::asmb::detail::compiled_line_numbers(std::span<MachineIR *const> program) {
  std::unordered_map<const MachineIR *, u32> ret;
  u32 number = 1;
  for (const auto *line : formatted_lines(program)) {
    for_each_line(line->children(), [&](const MachineIR *nested) { ret.emplace(nested, number); });
    ret.emplace(line, number++);
  }
  return ret;
}

std::vector<pepp::bts::LineRow> pepp::tc::asmb::detail::source_line_rows(const std::vector<Section> &prog,
                                                                         const AddressTable &addrs,
                                                                         const DebugLineFiles &files,
                                                                         DebugFileTable &file_table) {
  std::unordered_map<const MachineIR *, support::PresumedLocation> locations;
  if (files.context) locations = loc_locations(*files.context);
  const auto coordinates_of = [&](const SectionDescriptor &desc,
                                  const MachineIR &line) -> std::optional<DeclarationCoordinates> {
    if (line.location.physical_line() == 0) return std::nullopt;
    else if (!desc.flags.x || locations.empty()) return file_table.coordinates(line.location);
    else if (const auto it = locations.find(&line); it == locations.end()) return std::nullopt;
    else return DeclarationCoordinates{file_table.file_number(it->second.file), it->second.line};
  };
  return line_rows(prog, addrs, coordinates_of);
}

std::vector<pepp::bts::LineRow>
pepp::tc::asmb::detail::assembly_line_rows(const std::vector<Section> &prog, const AddressTable &addrs,
                                           const DebugLineFiles &files,
                                           bits::span<const pepp::bts::LineRow> source_rows) {
  if (!files.context || files.origin == AssemblyOrigin::Preprocessor) return {};
  const bool compiled = files.origin == AssemblyOrigin::Compiler;
  std::unordered_map<const MachineIR *, u32> numbers;
  if (compiled) numbers = compiled_line_numbers(files.context->lines());
  const auto coordinates_of = [&](const SectionDescriptor &,
                                  const MachineIR &line) -> std::optional<DeclarationCoordinates> {
    const u32 number = compiled ? numbers.at(&line) : line.location.physical_line();
    if (number == 0) return std::nullopt;
    else return DeclarationCoordinates{1, number};
  };
  auto ret = line_rows(prog, addrs, coordinates_of);
  if (!compiled && std::ranges::equal(ret, source_rows)) return {};
  else return ret;
}

pepp::bts::LineProgramHeader pepp::tc::asmb::detail::debug_line_header(u8 address_size, std::string_view directory,
                                                                       std::string_view file,
                                                                       bits::span<const std::string> other_files) {
  pepp::bts::LineProgramHeader ret;
  ret.address_size = address_size;
  // Instructions and data directives may be any number of bytes long.
  ret.minimum_instruction_length = 1;
  ret.maximum_operations_per_instruction = 1;
  ret.default_is_stmt = true;
  ret.line_base = -5;
  ret.line_range = 14;
  ret.standard_opcode_lengths = {0, 1, 1, 1, 1, 0, 0, 0, 1, 0, 0, 1};
  // Section 6.2.4 item 16: entry 0 is the current directory of the compilation.
  ret.directories = {std::string(directory)};
  // Section 6.2.4 item 20 makes entry 0 the primary source file. Repeating it as entry 1, as GCC does, matches the
  // file register's initial value of 1 (Table 6.4), so its rows need no DW_LNS_set_file and binutils finds file 1.
  ret.files = {{.path = std::string(file), .directory_index = 0}, {.path = std::string(file), .directory_index = 0}};
  for (const auto &other : other_files) ret.files.push_back({.path = other, .directory_index = 0});
  return ret;
}

std::string pepp::tc::asmb::listing_file(const DebugLineFiles &files, ListingKind kind, std::string_view extension) {
  const bool has_listing = files.listing && !files.listing->empty();
  if (has_listing && kind == ListingKind::Assembler) return *files.listing;
  std::filesystem::path ret(has_listing ? std::string_view(*files.listing) : source_unit_name(files));
  return ret.replace_extension(extension).string();
}

std::string pepp::tc::asmb::assembly_file(const DebugLineFiles &files) {
  const auto source = source_unit_name(files);
  if (files.origin != AssemblyOrigin::Compiler) return std::string(source);
  else return std::filesystem::path(source).stem().string() + ".s";
}
