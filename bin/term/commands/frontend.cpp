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
#include <iterator>
#include <ranges>
#include <system_error>
#include <utility>
#include "core/compile/ir_ssa/module.hpp"
#include "core/langs/ssa/parser.hpp"

namespace {

using namespace pepp::tc;

std::string_view severity_label(Severity sev) noexcept {
  switch (sev) {
  case Severity::Note: return "note";
  case Severity::Warning: return "warning";
  case Severity::Error: return "error";
  case Severity::Fatal: return "fatal error";
  }
  return "error";
}

void print_message(const support::SourceFileTable &sources, const support::SourceLocation &where,
                   std::string_view label, std::string_view message, std::string_view default_file) {
  const std::string_view file = where.file ? sources.name(where.file) : default_file;
  if (!file.empty()) {
    std::cerr << file;
    // A span without a file is not a position in the default file.
    if (where.file && where.span.valid()) {
      const auto pos = where.span.lower();
      std::cerr << ':' << (static_cast<u32>(pos.row) + 1) << ':' << (static_cast<u32>(pos.column) + 1);
    }
    std::cerr << ": ";
  }
  std::cerr << label << ": " << message << '\n';
}

} // namespace

std::optional<pepp::tc::DataLayout> term::parse_march(std::string_view march) {
  auto ret = pepp::tc::find_data_layout(march);
  if (!ret) std::cerr << "error: unsupported target architecture '" << march << "' (expected rv32 or pep10)\n";
  return ret;
}

bool term::parse_il(ssa::Module &module, support::SourceFileTable &sources, std::string_view text,
                    std::string_view input_file, std::string_view march) {
  std::optional<DataLayout> march_layout;
  if (!march.empty()) {
    march_layout = parse_march(march);
    if (!march_layout) return false;
    module.layout = *march_layout;
  }

  DiagnosticTable diagnostics;
  const auto file = sources.find_or_add(std::string(input_file));
  ssa::parse(diagnostics, module, sources, text, file);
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
  const std::filesystem::path host_path(path);
  // Opening a directory succeeds and reads as an empty file, so reject it here.
  std::error_code error;
  if (!std::filesystem::is_regular_file(host_path, error)) return std::nullopt;
  std::ifstream in(host_path, std::ios::binary);
  if (!in.is_open()) return std::nullopt;
  return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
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
                             std::string_view default_file, Severity least_severity) {
  for (const auto &[where, diag] : diagnostics) {
    if (diag.severity < least_severity) continue;
    print_message(sources, where, severity_label(diag.severity), diag.message, default_file);
    for (const auto &note : diag.notes)
      print_message(sources, note.where, severity_label(Severity::Note), note.message, default_file);
  }
}

bool term::write_output(const std::string &path, std::string_view text) {
  if (path == "-") std::cout << text;
  else {
    std::ofstream out(path, std::ios::binary);
    if (!out.is_open()) {
      std::cerr << "error: cannot open output file '" << path << "'\n";
      return false;
    }
    out << text;
  }
  return true;
}

void term::replace_gcc_options(std::vector<const char *> &args) {
  static constexpr std::pair<std::string_view, const char *> replacements[] = {
      {"-O", "-O1"}, {"-W", "-Wextra"}, {"-g", "-g2"}, {"-M", "--dependencies"}};
  const auto command = std::ranges::find_if(
      args, [](std::string_view arg) { return arg == "cc" || arg == "pcc" || arg == "cpp" || arg == "il"; });
  for (auto &arg : std::ranges::subrange(command, args.end()))
    for (const auto &[option, replacement] : replacements)
      if (option == arg) arg = replacement;
}
