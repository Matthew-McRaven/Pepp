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
#include <filesystem>
#include <iostream>
#include <iterator>
#include <string_view>
#include <utility>
#include "core/compile/diagnostic/format.hpp"
#include "core/driver/c_driver.hpp"
#include "core/io/disk_filesystem_provider.hpp"
#include "core/langs/c/pp/dependencies.hpp"
#include "core/langs/c/pp/preproc.hpp"
#include "core/langs/c/pp/preprocessed_writer.hpp"
#include "frontend.hpp"

namespace term {
using namespace pepp::tc;
using namespace pepp::tc::c;
namespace {

// Returns the standard for a GCC -std name (e.g., c17, gnu17), or nullopt if the name is unknown.
std::optional<LangStandard> parse_std(std::string_view name) {
  if (name.starts_with("gnu")) name.remove_prefix(3);
  else if (name.starts_with('c')) name.remove_prefix(1);
  else return std::nullopt;

  if (name == "89" || name == "90") return LangStandard::C89;
  else if (name == "99" || name == "9x") return LangStandard::C99;
  else if (name == "11" || name == "1x") return LangStandard::C11;
  else if (name == "17" || name == "18") return LangStandard::C17;
  else if (name == "23" || name == "2x") return LangStandard::C23;
  return std::nullopt;
}

void add_dependency_options(CLI::App &command, DependencyOptions &options) {
  command.add_flag("--dependencies", options.dependencies,
                   "Also spelled -M. Write a make rule listing the files read, but do not compile");
  command.add_flag("-MM,--user-dependencies", options.user_dependencies, "Like -M, without system headers");
  command.add_flag("-MD,--write-dependencies", options.write_dependencies, "Also write the rule of -M to a .d file");
  command.add_flag("-MMD,--write-user-dependencies", options.write_user_dependencies,
                   "Like -MD, without system headers");
  command.add_option("-MF", options.file, "Write the rule to the file ('-' for stdout)")
      ->option_text("<file>")
      ->take_last();
  command.add_flag("-MP", options.use_phony_targets, "Add an empty rule for each header");
  // Must add -MT first. CLI11 runs callbacks in this order, and -MT replaces the list that -MQ appends to.
  command.add_option("-MT", options.targets, "Set the target of the rule")
      ->option_text("<target>")
      ->allow_extra_args(false);
  command
      .add_option_function<std::vector<std::string>>(
          "-MQ",
          [&options](const std::vector<std::string> &targets) {
            for (const auto &target : targets) options.targets.push_back(quote_make_name(target));
          },
          "Like -MT, but quote characters that are special to make")
      ->option_text("<target>")
      ->allow_extra_args(false);
}

} // namespace

std::optional<CompileOptions> PreprocessorOptions::compile_options() const {
  const auto standard = parse_std(std_name);
  if (!standard) {
    std::cerr << "error: unsupported C standard '" << std_name
              << "' (expected c89, c99, c11, c17, c23, or a GNU name such as gnu23)\n";
    return std::nullopt;
  }
  const bool changes_rule =
      !dependencies.file.empty() || !dependencies.targets.empty() || dependencies.use_phony_targets;
  if (changes_rule && !dependencies.replaces_output() && !dependencies.writes_file()) {
    std::cerr << "error: '-MF', '-MT', '-MQ' and '-MP' require '-M', '-MM', '-MD' or '-MMD'\n";
    return std::nullopt;
  }
  CompileOptions ret{.std = *standard,
                     // In GCC, -M and -MM imply -w.
                     .suppress_warnings = suppress_warnings || dependencies.replaces_output(),
                     .warnings_as_errors = warnings_as_errors,
                     .gnu_keywords = std_name.starts_with("gnu")};
  for (const auto &dir : quote_dirs) ret.include_dirs.push_back({.path = dir, .quote_only = true});
  for (const auto &dir : include_dirs) ret.include_dirs.push_back({.path = dir});
  for (const auto &dir : system_dirs) ret.include_dirs.push_back({.path = dir, .is_system = true});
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
  command.add_option("-include", options.includes, "Include a file before each source file")
      ->option_text("<file>")
      ->allow_extra_args(false);
  command.add_flag("-nostdinc", options.no_standard_includes, "Do not search the standard include directory");
  command
      .add_option("-resource-dir", options.resource_dir,
                  "Read the standard headers and the runtime from a directory laid out like Pepp's core/crt. A .tar "
                  "or .tar.zst supplies no headers")
      ->option_text("<path>");
  add_dependency_options(command, options.dependencies);
  // Trigger -D and -U during parsing to record their command-line order.
  const auto macro = [&options](bool undefines) {
    return [&options, undefines](const std::vector<std::string> &texts) {
      for (const auto &text : texts) options.macros.push_back({.text = text, .undefines = undefines});
    };
  };
  command
      .add_option_function<std::vector<std::string>>("-D", macro(false),
                                                     "Define a macro (NAME, NAME=VALUE or NAME(PARAMETERS)=VALUE)")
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
  static const pepp::bts::DiskFilesystemProvider disk({});
  ctx.vfs().set_fallback(disk);
  if (!options.no_standard_includes) add_default_include_paths(ctx, options.resource_dir);
  for (const auto &macro : options.macros)
    if (macro.undefines) pp.undef(macro.text);
    else pp.define(macro.text);

  if (input_file != "-") return pp.open_file(input_file, options.includes);
  std::string stdin_text{std::istreambuf_iterator<char>(std::cin), std::istreambuf_iterator<char>()};
  return pp.open_string(display_name(input_file), std::move(stdin_text), options.includes);
}

Severity least_severity(const CompileOptions &options) {
  return options.suppress_warnings ? Severity::Error : Severity::Note;
}

void print_diagnostics(const CompileContext &ctx, const DiagnosticTable &diagnostics, std::string_view default_file) {
  const auto presumed_location = [&ctx](const support::SourceLocation &where) {
    return ctx.locations().presumed_location(where);
  };
  std::cerr << format_diagnostics(diagnostics, ctx.sources(), default_file, least_severity(ctx.options()),
                                  presumed_location);
}

bool write_dependencies(const CompileContext &ctx, const Preprocessor &pp, const DependencyOptions &options,
                        const std::string &default_target, const std::string &output_file) {
  if (!options.replaces_output() && !options.writes_file()) return true;
  DependencyOutputOptions output_options{.targets = options.targets,
                                         .include_system_headers = options.include_system_headers(),
                                         .use_phony_targets = options.use_phony_targets};
  if (output_options.targets.empty()) output_options.targets.push_back(quote_make_name(default_target));

  std::string file = options.file;
  if (file.empty())
    file = options.writes_file() ? std::filesystem::path(output_file).replace_extension(".d").string() : output_file;
  return write_output(file, to_make_rule(ctx.sources(), pp.dependencies(), output_options));
}

std::optional<std::string> preprocess_source(CompileContext &ctx, Preprocessor &pp, const PreprocessorOptions &options,
                                             const std::string &input_file) {
  PreprocessedWriter writer(ctx, !options.suppress_line_markers);
  if (const auto opened = open_source(ctx, pp, options, input_file); !opened) {
    report_error(ctx, opened.error());
  } else {
    for (const Token *tok = pp.next_token(); !tok->is_eof(); tok = pp.next_token()) writer.add(*tok);
  }

  print_diagnostics(ctx, ctx.diagnostics());
  if (ctx.has_errors()) return std::nullopt;
  return writer.finish();
}

bool preprocess_file(const Subtarget &subtarget, const CompileOptions &compile_options,
                     const PreprocessorOptions &options, const std::string &input_file,
                     const std::string &output_file) {
  CompileContext ctx(subtarget, compile_options);
  Preprocessor pp(ctx);
  const auto text = preprocess_source(ctx, pp, options, input_file);
  if (!text) return false;
  const std::string object_file = default_name(input_file, ".o");
  const auto &dependencies = options.dependencies;
  // If the output is stdout, name the .d file after the object.
  const bool use_object_name = dependencies.writes_file() && output_file == "-";
  if (!write_dependencies(ctx, pp, dependencies, object_file, use_object_name ? object_file : output_file))
    return false;
  return dependencies.replaces_output() || write_output(output_file, *text);
}

} // namespace term
