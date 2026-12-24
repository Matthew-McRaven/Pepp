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
#include "preprocessor_options.hpp"
#include <CLI11.hpp>
#include <iostream>
#include <iterator>
#include <string_view>
#include <utility>
#include "core/langs/c/pp/output.hpp"
#include "core/langs/c/pp/preproc.hpp"
#include "frontend.hpp"

namespace term {
using namespace pepp::tc;
using namespace pepp::tc::c;
namespace {

// Returns the standard for a GCC -std name (e.g., c17, gnu17), or nullopt if the name is unknown.
std::optional<CStd> parse_std(std::string_view name) {
  if (name.starts_with("gnu")) name.remove_prefix(3);
  else if (name.starts_with('c')) name.remove_prefix(1);
  else return std::nullopt;

  if (name == "89" || name == "90") return CStd::C89;
  else if (name == "99" || name == "9x") return CStd::C99;
  else if (name == "11" || name == "1x") return CStd::C11;
  else if (name == "17" || name == "18") return CStd::C17;
  else if (name == "23" || name == "2x") return CStd::C23;
  return std::nullopt;
}

} // namespace

std::optional<CompileOptions> PreprocessorOptions::compile_options() const {
  const auto standard = parse_std(std_name);
  if (!standard) {
    std::cerr << "error: unsupported C standard '" << std_name
              << "' (expected c89, c99, c11, c17, c23, or a GNU name such as gnu23)\n";
    return std::nullopt;
  }
  CompileOptions ret{.std = *standard,
                     .suppress_warnings = suppress_warnings,
                     .warnings_as_errors = warnings_as_errors,
                     .gnu_keywords = std_name.starts_with("gnu")};
  for (const auto &dir : quote_dirs) ret.include_dirs.push_back({dir, true});
  for (const auto &dir : include_dirs) ret.include_dirs.push_back({dir});
  for (const auto &dir : system_dirs) ret.include_dirs.push_back({dir});
  return ret;
}

void add_preprocessor_options(CLI::App &command, PreprocessorOptions &options) {
  // Trigger -std and -ansi during parsing, since the last one on the command line must win.
  command.add_option("-std", options.std_name, "C language standard (c89, c99, c11, c17, c23, or gnu89 to gnu23)")
      ->capture_default_str()
      ->option_text("<std>")
      ->trigger_on_parse();
  command.add_flag_callback("-ansi", [&options] { options.std_name = "c89"; }, "Same as -std=c89")->trigger_on_parse();
  command.add_option("-I", options.include_dirs, "Add directory to include search path")
      ->option_text("<dir>")
      ->allow_extra_args(false);
  command.add_option("-iquote", options.quote_dirs, "Add directory to quoted include search path")
      ->option_text("<dir>")
      ->allow_extra_args(false);
  command.add_option("-isystem", options.system_dirs, "Add directory to system include search path")
      ->option_text("<dir>")
      ->allow_extra_args(false);
  // Trigger -D and -U during parsing to record their command-line order.
  const auto macro = [&options](bool undefines) {
    return [&options, undefines](const std::vector<std::string> &texts) {
      for (const auto &text : texts) options.macros.push_back({.text = text, .undefines = undefines});
    };
  };
  command.add_option_function<std::vector<std::string>>("-D", macro(false), "Define a macro (NAME or NAME=VALUE)")
      ->option_text("<macro>")
      ->allow_extra_args(false)
      ->trigger_on_parse();
  command.add_option_function<std::vector<std::string>>("-U", macro(true), "Undefine a macro")
      ->option_text("<macro>")
      ->allow_extra_args(false)
      ->trigger_on_parse();
  command.add_flag("-P", options.suppress_line_markers, "Inhibit generation of #line markers");
  command.add_flag("-w", options.suppress_warnings, "Suppress all warnings");
  command
      .add_option_function<std::vector<std::string>>(
          "-W",
          [&options](const std::vector<std::string> &names) {
            for (const auto &name : names)
              if (name == "error" || name == "no-error") options.warnings_as_errors = name == "error";
              // In GCC, `-Wa,`, `-Wl,` and `-Wp,` pass options to other tools, so cc cannot ignore them.
              else if (name.starts_with("a,") || name.starts_with("l,") || name.starts_with("p,"))
                throw CLI::ValidationError("-W" + name, "not supported");
          },
          "With 'error', make warnings errors. Other names, including 'error=<name>', are ignored")
      ->option_text("<warning>")
      ->allow_extra_args(false);
}

std::expected<void, PPError> open_source(CompileContext &ctx, Preprocessor &pp, const PreprocessorOptions &options,
                                         const std::string &input_file) {
  ctx.vfs().set_fallback(read_text);
  for (const auto &macro : options.macros)
    if (macro.undefines) pp.undef(macro.text);
    else pp.define_cli(macro.text);

  if (input_file != "-") return pp.open_file(input_file);
  std::string stdin_text{std::istreambuf_iterator<char>(std::cin), std::istreambuf_iterator<char>()};
  return pp.open_string(display_name(input_file), std::move(stdin_text));
}

bool preprocess_file(const DataLayout &layout, const CompileOptions &compile_options,
                     const PreprocessorOptions &options, const std::string &input_file,
                     const std::string &output_file) {
  CompileContext ctx(layout, compile_options);
  Preprocessor pp(ctx);
  PreprocessedWriter writer(ctx, !options.suppress_line_markers);
  if (const auto opened = open_source(ctx, pp, options, input_file); !opened) {
    report_error(ctx, opened.error());
  } else {
    for (const Token *tok = pp.next_token(); !tok->is_eof(); tok = pp.next_token()) writer.add(*tok);
  }

  print_diagnostics(ctx.diagnostics(), ctx.sources());
  return !ctx.has_errors() && write_output(output_file, writer.finish());
}

} // namespace term
