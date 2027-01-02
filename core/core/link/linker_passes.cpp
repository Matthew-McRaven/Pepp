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

#include "core/link/linker_passes.hpp"
#include <algorithm>
#include <filesystem>
#include <fmt/format.h>
#include <iterator>
#include <memory>
#include <string>
#include <system_error>
#include <utility>
#include <variant>
#include "core/link/pass_populate_group.hpp"
#include "core/link/script_inputs.hpp"
#include "link_options.hpp"

using namespace pepp;
using namespace pepp::link;

pepp::link::LinkContext pepp::link::do_link(LinkOptions &&options) {
  LinkContext ret;
  const bool replaces_default_script = std::ranges::any_of(
      options.inputs, [](const LinkInput &input) { return std::holds_alternative<LinkInput::Script>(input.source); });
  // Parse scripts prior to creating group so that OUTPUT_* directives can determine ELF type.
  // Replace scripts with the files of their INPUT/GROUP commands, preserving input order.
  auto [inputs, script] = parse_scripts(ret.diagnostics, std::move(options.inputs), options.library_path);
  ret.script = std::move(script);
  for (const auto &input : inputs) ret.input_names.push_back(input_file_name(input.source));
  if (ret.diagnostics.count(Severity::Fatal) > 0) return ret;
  // TODO: apply section_start, emulation, exclude_libs and retain_symbols, which have no effect yet.
  /*
   * Construct PackedInputElfGroup
   */
  // TODO: remove files named by -exclude-libs
  // TODO: create a dummy file containing linker-synthesized symbols. This file must be at the highest priority
  auto detected = detect_group_type(inputs);
  // Without an ELF, every input is empty or bad. Choose an arbitrary input type to avoid a null group.
  if (detected) ret.group = std::move(*detected);
  else ret.group = std::make_unique<bts::PackedInputElfGroup<bts::ElfBits::b32, bts::ElfEndian::le>>();
  if (!populate_group(ret.diagnostics, ret.group, std::move(inputs), ret.liveness)) return ret;
  else if (!detected) {
    ret.diagnostics.add({Severity::Fatal, LinkCode::NoInputs});
    return ret;
  }
  // TODO: check in the ld manual whether the default script belongs after the scripts given as input files.
  if (!replaces_default_script) {
    auto defaults = default_script(std::visit([](const auto &group) { return machine_of(*group); }, ret.group));
    auto &commands = ret.script.commands;
    commands.insert(commands.begin(), std::make_move_iterator(defaults.commands.begin()),
                    std::make_move_iterator(defaults.commands.end()));
  }
  std::visit([&](auto &ptr) { link_group(ret, *ptr, options); }, ret.group);
  return ret;
}

void pepp::link::close_output(LinkContext &context, const std::optional<std::filesystem::path> &path,
                              const std::optional<std::filesystem::path> &temporary, bool keep_on_error) {
  namespace fs = std::filesystem;
  static const auto out_perms = fs::perms::owner_exec | fs::perms::group_exec | fs::perms::others_exec;
  // The in-memory copy is the only copy of an anonymous output, so keep it even with errors.
  if (!path) return;

  const bool wrote_output = context.output != nullptr;
  const bool keep_output = context.ok() || (keep_on_error && context.diagnostics.count(Severity::Fatal) == 0);
  const auto report_failed_write = [&] {
    context.diagnostics.add({Severity::Fatal, LinkCode::CannotWriteOutput, ScriptMessage{path->string()}});
  };
  if (!temporary) {
    if (wrote_output && keep_output && !copy_output(*context.output, *path)) report_failed_write();
    return;
  }
  // Must release the mapping before renaming+removing, since Windows fails for memory-mapped files.
  context.output.reset();
  std::error_code error;
  if (wrote_output && keep_output) {
    // Close the inputs, since path may be one of them and Windows refuses to replace a mapped file. With errors, keep
    // them open so that describe() can report file and symbol names.
    if (context.ok()) context.group = {};
    fs::permissions(*temporary, out_perms, fs::perm_options::add, error);
    fs::rename(*temporary, *path, error);
    if (!error) context.output = bts::MappedFile::open_readonly(path->string());
    else report_failed_write();
  } else fs::remove(*temporary, error);
}
