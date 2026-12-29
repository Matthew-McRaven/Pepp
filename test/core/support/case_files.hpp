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

// The inputs and large expected texts of tests under test/core, embedded from each directory named "cases".
// To add a whole expected text, write the input and an empty expected file per target, build, and record with
// `PEPP_TEST_RECORD=test/core test-core "<test name>"` at the repository root. Review the diff before committing.
// Expected files with the extension .d hold line patterns, written by hand.
namespace case_files {

// Returns the paths of the directory's inputs with the extension, in alphabetical order. Paths start at test/core.
// Fails the test if there is no input.
std::vector<std::string> list(const std::string &directory, const std::string &extension);

// Returns the path of the input's expected file for the target (e.g., sizeof.rv32.expected.ast), or nullopt if none.
std::optional<std::string> expected_path(const std::string &input, std::string_view target, std::string_view extension);

// Returns the path of the expected file of an input without targets (e.g., sroa.expected.pept).
std::string expected_path(const std::string &input);

// Fails the test if the file does not exist.
std::string read(const std::string &path);

// Fails the test at the first line where the text differs from the expected file.
void check_text(const std::string &expected_path, const std::string &text);

// Returns the first mismatch, or "" if none. The patterns use the syntax of test/run_dump_test.py, each for one line.
std::string regexp_diff(const std::string &text, const std::string &expected);

} // namespace case_files
