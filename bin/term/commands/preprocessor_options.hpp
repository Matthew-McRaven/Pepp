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

#pragma once

#include <expected>
#include <optional>
#include <string>
#include <string_view>
#include <vector>
#include "core/compile/target/subtarget.hpp"
#include "core/langs/c/context.hpp"
#include "core/langs/c/options.hpp"
#include "core/langs/c/pp/dependencies.hpp"
#include "core/langs/c/pp/error.hpp"

namespace CLI {
class App;
} // namespace CLI

namespace pepp::tc::c {
class Preprocessor;
}

namespace term {

// GCC's -M options, which list the files read in a make rule.
struct DependencyOptions {
  // Set by -M, -MM, -MD and -MMD, in this order.
  bool dependencies = false;
  bool user_dependencies = false;
  bool write_dependencies = false;
  bool write_user_dependencies = false;
  // The -MF file. If empty, use GCC's default name.
  std::string file;
  // Quoted for make by -MQ, but not by -MT. If empty, use GCC's default.
  std::vector<std::string> targets;
  bool use_phony_targets = false;

  // If true, write the rule instead of preprocessed text.
  bool replaces_output() const { return dependencies || user_dependencies; }
  // If true, write the rule to a file named after the output.
  bool writes_file() const { return write_dependencies || write_user_dependencies; }
  // Like GCC, prefer -M and -MM to -MD and -MMD, then the option without system headers.
  bool include_system_headers() const { return replaces_output() ? !user_dependencies : !write_user_dependencies; }
};

struct PreprocessorOptions {
  struct MacroOption {
    // NAME, NAME=VALUE or NAME(PARAMETERS)=VALUE for -D, and NAME for -U.
    std::string text;
    bool undefines = false;
  };

  std::string std_name = "gnu23";
  std::vector<std::string> quote_dirs;
  std::vector<std::string> include_dirs;
  std::vector<std::string> system_dirs;
  // The -D and -U options in command-line order.
  std::vector<MacroOption> macros;
  // The -include files.
  std::vector<std::string> includes;
  // Set by -nostdinc.
  bool no_standard_includes = false;
  // The -resource-dir path, laid out like core/crt. If empty, use the compiled-in runtime and headers.
  std::string resource_dir;
  DependencyOptions dependencies;
  bool suppress_line_markers = false;
  bool suppress_warnings = false;
  bool warnings_as_errors = false;

  // Returns nullopt after printing an error if the -std value is unknown, or if -MF, -MT, -MQ or -MP has no effect.
  std::optional<pepp::tc::c::CompileOptions> compile_options() const;
};

void add_preprocessor_options(CLI::App &command, PreprocessorOptions &options);
// Applies the -nostdinc, -resource-dir, -D, -U and -include options, then opens a source file, or stdin for '-'.
std::expected<void, pepp::tc::c::PPError> open_source(pepp::tc::c::CompileContext &ctx, pepp::tc::c::Preprocessor &pp,
                                                      const PreprocessorOptions &options,
                                                      const std::string &input_file);
// Returns the lowest severity to print, which -w raises to Error.
pepp::tc::Severity least_severity(const pepp::tc::c::CompileOptions &options);
// Prints the diagnostics to stderr at their presumed locations.
void print_diagnostics(const pepp::tc::c::CompileContext &ctx, const pepp::tc::DiagnosticTable &diagnostics,
                       std::string_view default_file = {});
// Writes the make rule if requested, naming the file of -MD after the output. Returns false after printing an error.
bool write_dependencies(const pepp::tc::c::CompileContext &ctx, const pepp::tc::c::Preprocessor &pp,
                        const DependencyOptions &options, const std::string &default_target,
                        const std::string &output_file);
// Preprocesses a source and prints its messages. Returns nullopt after an error.
std::optional<std::string> preprocess_source(pepp::tc::c::CompileContext &ctx, pepp::tc::c::Preprocessor &pp,
                                             const PreprocessorOptions &options, const std::string &input_file);
// Preprocesses a source into the output file ('-' for stdout), or writes only the rule of -M there. Returns false after
// printing an error.
bool preprocess_file(const pepp::tc::Subtarget &subtarget, const pepp::tc::c::CompileOptions &compile_options,
                     const PreprocessorOptions &options, const std::string &input_file, const std::string &output_file);

} // namespace term
