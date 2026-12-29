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

#include "core/driver/executable.hpp"
#include <algorithm>
#include <optional>
#include <utility>
#include <variant>
#include <fmt/format.h>
#include "core/formats/elf/packed_io.hpp"
#include "core/langs/asmb/debug_line.hpp"
#include "core/langs/c/pp/preproc.hpp"
#include "core/link/linker_passes.hpp"
#include "core/link/map_file.hpp"

namespace pepp::tc {
namespace {

// Returns the object assembled from the source.
DriverResult build_object(AssemblySource &file) {
  std::visit([&](auto &options) { options.debug_files.source = options.debug_files.source.value_or(file.name); },
             file.options);
  return assemble(file.options, file.formatting, std::move(file.source));
}

// Returns the Pep/10 object compiled from the source.
DriverResult build_object(CSource &file) {
  c::CompileContext ctx(pep10_data_layout(), std::move(file.options));
  ctx.vfs() = std::move(file.vfs);
  add_default_include_paths(ctx);
  c::Preprocessor pp(ctx);
  file.driver_options.debug_files.source = file.driver_options.debug_files.source.value_or(file.name);
  return compile(ctx, pp, pp.open_string(file.name, std::move(file.source)), file.driver_options);
}

} // namespace

bool ExecutableResult::ok() const { return link && link->ok() && link->output; }

std::shared_ptr<const bts::AMemorySource> ExecutableResult::executable() const {
  if (!link || !link->output) return nullptr;
  return std::make_shared<bts::MappedFileSource>(link->output);
}

bts::AnyInputElf ExecutableResult::open() const { return bts::open_input_elf(executable()); }

std::expected<std::vector<bts::LineRange>, std::string>
ExecutableResult::linked_rows(std::size_t index, std::span<const bts::LineRange> rows) const {
  if (!executable()) return std::unexpected("the build did not link");
  std::vector<bts::LineRange> ret(rows.begin(), rows.end());

  // File IDs start at 1, and the sources' objects are the first inputs.
  const bts::ElfFileID file(static_cast<u32>(index + 1));
  const auto absolute = bits::to_underlying(bts::SectionIndices::SHN_ABS);
  for (auto &row : ret) {
    if (row.section == absolute) continue;
    const auto address = link::section_address(*link, {file, row.section});
    if (!address) return std::unexpected(fmt::format("line {} is in a discarded section", row.line));
    row.section = absolute, row.start += *address, row.end += *address;
  }
  return ret;
}

std::expected<std::vector<std::string>, std::string> ExecutableResult::listing(std::size_t index,
                                                                               asmb::ListingKind kind) {
  const auto &listings = assemblies.at(index).listings;
  const auto it = listings.find(kind);
  if (it == listings.end())
    return std::unexpected("the listing was not requested, or assembly failed before generating object code");
  const auto rows = linked_rows(index, it->second.rows);
  if (!rows) return std::unexpected(rows.error());
  return format_listing(open(), *rows, it->second);
}

std::optional<std::pair<std::size_t, u32>> detail::link_source_line(ExecutableResult &result,
                                                                    const link::Diagnostic &diagnostic) {
  const link::RelocationSite *site = nullptr;
  if (const auto *at = std::get_if<link::RelocationSite>(&diagnostic.subject)) site = at;
  else if (const auto *undefined = std::get_if<link::UndefinedReference>(&diagnostic.subject)) site = &undefined->site;
  if (site == nullptr) return std::nullopt;

  // File IDs start at 1, and the sources' objects are the first inputs.
  if (const auto file = site->section.file.value; file == 0 || file > result.assemblies.size()) return std::nullopt;
  else if (const auto *object = result.assemblies[file - 1].elf(); object == nullptr) return std::nullopt;
  else if (const auto row = std::ranges::find_if(object->source_lines,
                                                 [&](const bts::LineRange &row) {
                                                   return row.section == site->section.index &&
                                                          row.start <= site->offset && site->offset < row.end;
                                                 });
           row != object->source_lines.end())
    return std::pair<std::size_t, u32>{file - 1, row->line};
  else return std::nullopt;
}

ExecutableResult assemble_and_link(ExecutableSpec spec) {
  ExecutableResult ret;
  std::vector<link::LinkInput> inputs;
  for (auto &source : spec.sources)
    std::visit(
        [&](auto &file) {
          auto &built = ret.assemblies.emplace_back(build_object(file));
          if (auto *object = built.elf())
            inputs.push_back({link::LinkInput::Opened{file.name, bts::OpenedInput{to_input_elf(*object)}}});
        },
        source);
  if (inputs.size() != spec.sources.size()) return ret;

  for (auto &input : spec.link.inputs) inputs.push_back(std::move(input));
  spec.link.inputs = std::move(inputs);
  ret.link = link::do_link(std::move(spec.link));
  return ret;
}

} // namespace pepp::tc
