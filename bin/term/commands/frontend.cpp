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
#include <fmt/format.h>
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

void term::add_target_options(CLI::App &command, TargetOptions &options) {
  // Like GCC, use the last of repeated options.
  command.add_option("-march", options.march, "Target architecture and its extensions (pep10, rv32 or rv32i)")
      ->capture_default_str()
      ->option_text("<arch>")
      ->take_last();
  add_mabi_option(command, options.mabi);
}

void term::add_mabi_option(CLI::App &command, std::string &mabi) {
  command.add_option("-mabi", mabi, "Calling convention of a RISC-V target (ilp32)")->option_text("<abi>")->take_last();
}

std::expected<riscv::Extensions, std::string> term::parse_riscv_march(std::string_view march) {
  // TODO: include M once the compiler, assembler and simulator support it.
  if (march == "rv32") return riscv::Extensions::I;
  return riscv::parse_isa_string(march).transform_error([march](const riscv::IsaStringError &error) {
    return fmt::format("'-march={}': {}", march, riscv::to_string(error));
  });
}

std::expected<void, std::string> term::check_mabi(pepp::Architecture arch, std::string_view mabi) {
  if (mabi.empty()) return {};
  else if (arch != pepp::Architecture::RISCV)
    return std::unexpected(fmt::format("unrecognized command-line option '-mabi={}'", mabi));
  else if (mabi != "ilp32")
    return std::unexpected(fmt::format("unrecognized argument in option '-mabi={}'\n"
                                       "note: valid arguments to '-mabi=' are: ilp32",
                                       mabi));
  return {};
}

namespace {
std::expected<Subtarget, std::string> parse_march(std::string_view march) {
  if (march.starts_with("rv"))
    return term::parse_riscv_march(march).transform(
        [](riscv::Extensions extensions) { return Subtarget{.layout = rv32_data_layout(), .extensions = extensions}; });
  else if (const auto layout = find_data_layout(march)) return Subtarget{.layout = *layout};
  return std::unexpected(fmt::format("unsupported target architecture '{}' (expected pep10, rv32 or rv32i)", march));
}
} // namespace

std::optional<Subtarget> term::parse_target(const TargetOptions &options) {
  const auto target = parse_march(options.march).and_then([&](const Subtarget &target) {
    return check_mabi(target.layout.arch, options.mabi).transform([&] { return target; });
  });
  if (target) return *target;
  std::cerr << fmt::format("error: {}\n", target.error());
  return std::nullopt;
}

bool term::parse_tac(tac::Module &module, support::SourceFileTable &sources, std::string_view input_file,
                     std::string_view march) {
  const auto text = read_text(input_file);
  if (!text) {
    std::cerr << "error: cannot open input file '" << input_file << "'\n";
    return false;
  }
  std::optional<Subtarget> march_target;
  if (!march.empty()) {
    march_target = parse_target({.march = std::string(march)});
    if (!march_target) return false;
    module.subtarget = *march_target;
  }

  DiagnosticTable diagnostics;
  const auto file = sources.find_or_add(std::string(input_file));
  tac::parse(diagnostics, module, sources, *text, file);
  print_diagnostics(diagnostics, sources);
  if (diagnostics.count(Severity::Error) > 0) return false;
  // parse() overwrites the -march layout with the file's target, so a different layout name means the two disagree.
  if (march_target && data_layout_name(module.subtarget.layout) != data_layout_name(march_target->layout)) {
    std::cerr << "error: -march " << march << " disagrees with the file's target "
              << data_layout_name(module.subtarget.layout) << '\n';
    return false;
  }
  return true;
}

std::optional<std::string> term::read_text(std::string_view path) {
  if (const auto text = pepp::bts::DiskFilesystemProvider({}).read_file(std::string(path))) return *text;
  else return std::nullopt;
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
