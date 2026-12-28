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

#include <optional>
#include <string>
#include <string_view>
#include <vector>
#include "core/compile/diagnostic/diagnostic_table.hpp"
#include "core/compile/diagnostic/format.hpp"
#include "core/compile/diagnostic/severity.hpp"
#include "core/compile/source/source_table.hpp"
#include "core/compile/target/data_layout.hpp"

namespace pepp::tc::tac {
struct Module;
}

namespace term {

// Returns the layout for a -march value. If there is none, prints an error and returns nullopt.
std::optional<pepp::tc::DataLayout> parse_march(std::string_view march);
// Reads an IL file into the module. A file's target must match -march, and a file without one takes that layout.
bool parse_tac(pepp::tc::tac::Module &module, pepp::tc::support::SourceFileTable &sources, std::string_view input_file,
               std::string_view march);
// Returns the contents of a regular file, or nullopt if it cannot be read.
std::optional<std::string> read_text(std::string_view path);
// Returns the name of an input file for diagnostics and debug information. For "-", returns "<stdin>".
std::string display_name(const std::string &input_file);
// Returns the input's file name, without its directory, with a new extension. GCC names default outputs this way.
std::string default_name(const std::string &input_file, const char *extension);
// Returns the working directory for debug information, or nullopt if it cannot be read.
std::optional<std::string> current_directory();
// Prints the diagnostics of at least the severity to stderr. One without a file gets the default file and no position.
void print_diagnostics(const pepp::tc::DiagnosticTable &diagnostics, const pepp::tc::support::SourceFileTable &sources,
                       std::string_view default_file = {}, pepp::tc::Severity least_severity = pepp::tc::Severity::Note,
                       const pepp::tc::PresumedLocationOf &presumed_location = {});
// Writes the text to the file, or to stdout for '-'. If the file cannot be opened, prints an error and returns false.
bool write_output(const std::string &path, std::string_view text);
// Rewrites arguments of cc, cpp and tac that CLI11 misreads (e.g., -MD as -M -D, or a bare -O taking the next
// argument).
void replace_gcc_options(std::vector<const char *> &args);

} // namespace term
