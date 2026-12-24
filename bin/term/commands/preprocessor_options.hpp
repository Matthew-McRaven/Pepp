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
#include <vector>
#include "core/compile/target/data_layout.hpp"
#include "core/langs/c/context.hpp"
#include "core/langs/c/options.hpp"
#include "core/langs/c/pp/error.hpp"

namespace CLI {
class App;
} // namespace CLI

namespace pepp::tc::c {
class Preprocessor;
}

namespace term {

struct PreprocessorOptions {
  struct MacroOption {
    // NAME or NAME=VALUE for -D, and NAME for -U.
    std::string text;
    bool undefines = false;
  };

  std::string std_name = "gnu23";
  std::vector<std::string> quote_dirs;
  std::vector<std::string> include_dirs;
  std::vector<std::string> system_dirs;
  // The -D and -U options in command-line order.
  std::vector<MacroOption> macros;
  bool suppress_line_markers = false;
  bool suppress_warnings = false;
  bool warnings_as_errors = false;

  // Returns nullopt after printing an error if the -std value is unknown.
  std::optional<pepp::tc::c::CompileOptions> compile_options() const;
};

void add_preprocessor_options(CLI::App &command, PreprocessorOptions &options);
// Applies the -D and -U options, then opens a C file, or stdin for '-'.
std::expected<void, pepp::tc::c::PPError> open_source(pepp::tc::c::CompileContext &ctx, pepp::tc::c::Preprocessor &pp,
                                                      const PreprocessorOptions &options,
                                                      const std::string &input_file);
// Preprocesses a C file into the output file, or stdout for '-'. Returns false after printing an error.
bool preprocess_file(const pepp::tc::DataLayout &layout, const pepp::tc::c::CompileOptions &compile_options,
                     const PreprocessorOptions &options, const std::string &input_file, const std::string &output_file);

} // namespace term
