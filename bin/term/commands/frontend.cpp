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
#include "frontend.hpp"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <ranges>
#include <system_error>
#include <utility>
#include "core/compile/diagnostic/format.hpp"
#include "core/compile/ir_tac/module.hpp"
#include "core/io/disk_filesystem_provider.hpp"
#include "core/langs/tac/parser.hpp"

using namespace pepp::tc;

std::optional<pepp::tc::DataLayout> term::parse_march(std::string_view march) {
  auto ret = pepp::tc::find_data_layout(march);
  if (!ret) std::cerr << "error: unsupported target architecture '" << march << "' (expected rv32 or pep10)\n";
  return ret;
}

bool term::parse_tac(tac::Module &module, support::SourceFileTable &sources, std::string_view input_file,
                     std::string_view march) {
  const auto text = read_text(input_file);
  if (!text) {
    std::cerr << "error: cannot open input file '" << input_file << "'\n";
    return false;
  }
  std::optional<DataLayout> march_layout;
  if (!march.empty()) {
    march_layout = parse_march(march);
    if (!march_layout) return false;
    module.layout = *march_layout;
  }

  DiagnosticTable diagnostics;
  const auto file = sources.find_or_add(std::string(input_file));
  tac::parse(diagnostics, module, sources, *text, file);
  print_diagnostics(diagnostics, sources);
  if (diagnostics.count(Severity::Error) > 0) return false;
  // parse() overwrites the -march layout with the file's target, so a different layout name means the two disagree.
  if (march_layout && data_layout_name(module.layout) != data_layout_name(*march_layout)) {
    std::cerr << "error: -march " << march << " disagrees with the file's target " << data_layout_name(module.layout)
              << '\n';
    return false;
  }
  return true;
}

std::optional<std::string> term::read_text(std::string_view path) {
  return pepp::bts::DiskFilesystemProvider({}).read_file(std::string(path));
}

std::string term::display_name(const std::string &input_file) { return input_file == "-" ? "<stdin>" : input_file; }

std::string term::default_name(const std::string &input_file, const char *extension) {
  return std::filesystem::path(input_file).stem().string() + extension;
}

std::optional<std::string> term::current_directory() {
  std::error_code error;
  const auto directory = std::filesystem::current_path(error);
  if (error) return std::nullopt;
  return directory.string();
}

void term::print_diagnostics(const DiagnosticTable &diagnostics, const support::SourceFileTable &sources,
                             std::string_view default_file, Severity least_severity,
                             const PresumedLocationOf &presumed_location) {
  std::cerr << format_diagnostics(diagnostics, sources, default_file, least_severity, presumed_location);
}

bool term::write_output(const std::string &path, std::string_view text) {
  std::ofstream file;
  if (path != "-") {
    file.open(path, std::ios::binary);
    if (!file.is_open()) {
      std::cerr << "error: cannot open output file '" << path << "'\n";
      return false;
    }
  }
  std::ostream &out = path == "-" ? std::cout : file;
  // A stream's destructor ignores a failed write, so flush here.
  if ((out << text).flush()) return true;
  std::cerr << "error: cannot write output file '" << path << "'\n";
  if (path == "-") return false;
  // Like GCC, delete a truncated output only if it is a regular file.
  file.close();
  std::error_code error;
  const auto status = std::filesystem::symlink_status(path, error);
  if (std::filesystem::is_regular_file(status)) std::filesystem::remove(path, error);
  return false;
}

void term::replace_gcc_options(std::vector<const char *> &args) {
  static constexpr std::pair<std::string_view, const char *> replacements[] = {
      {"-O", "-O1"}, {"-W", "-Wextra"}, {"-g", "-g2"}, {"-M", "--dependencies"}};
  const auto command = std::ranges::find_if(
      args, [](std::string_view arg) { return arg == "cc" || arg == "pcc" || arg == "cpp" || arg == "tac"; });
  for (auto &arg : std::ranges::subrange(command, args.end()))
    for (const auto &[option, replacement] : replacements)
      if (option == arg) arg = replacement;
}
